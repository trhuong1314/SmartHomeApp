/** @file app_environment.c
 * @brief Hai lịch đo độc lập cho nhiệt độ, độ ẩm và ánh sáng.
 */
#include "app.h"
#include "app_sync.h"
#include "clock_ms.h"
#include "i2c.h"
#include "bh1750.h"
#include "dht11_tim3.h"

#define DHT11_INTERVAL_MS        2500UL  // Kể cả lần đầu và lần thử sau lỗi
#define DHT11_GUARD_MS           30UL    // 19 ms START + 6 ms thu + 5 ms dự phòng
#define BH1750_SAMPLE_INTERVAL_MS   1000UL

static dht11_status_t dht_init;
static uint32_t last_dht_attempt_ms;
static uint32_t last_dht_valid_ms;
static bool dht_pending;
static volatile uint8_t obs_dht_temp;
static volatile uint8_t obs_dht_humi;
static volatile bool obs_dht_valid;
static volatile uint32_t obs_dht_error_count;
static volatile dht11_status_t obs_dht_last_error;

static uint32_t last_bh1750_attempt_ms;
static uint32_t last_bh1750_valid_ms;
static volatile uint16_t obs_lux;
static volatile bool obs_lux_valid;
static volatile uint32_t obs_bh1750_start_error_count;
static volatile uint32_t obs_bh1750_read_error_count;

void app_environment_status(bt_status_t *out, uint32_t now_ms)
{
    SNAPSHOT_ENTER();
    out->dht_valid = obs_dht_valid &&
        now_ms - last_dht_valid_ms < 2U * DHT11_INTERVAL_MS;
    out->temp = obs_dht_temp;
    out->humidity = obs_dht_humi;
    SNAPSHOT_EXIT();
    out->lux_valid = app_light_read(now_ms, &out->lux);
}

bool app_light_read(uint32_t now_ms, uint16_t *lux)
{
    SNAPSHOT_ENTER();
    const bool valid = lux && obs_lux_valid &&
        now_ms - last_bh1750_valid_ms < 2U * BH1750_SAMPLE_INTERVAL_MS;
    if (valid) *lux = obs_lux;
    SNAPSHOT_EXIT();
    return valid;
}

void app_dht_init(uint32_t timer_hz)
{
    dht_init = dht11_tim3_init(timer_hz);
    last_dht_attempt_ms = timebase_now_ms();
    obs_dht_error_count = (dht_init == DHT11_OK) ? 0U : 1U;
    obs_dht_last_error = dht_init;
}

void app_dht_poll(void)
{
    /* B5: kiểm tra khung mỗi lượt, không giữ CPU chờ 19 ms.
     * Hạn dự phòng chỉ hủy phép đo còn bận, không mất khung ISR đã chốt. */
    const uint32_t now_ms = timebase_now_ms();
    if (dht_pending) {
        if ((uint32_t)(now_ms - last_dht_attempt_ms) >= DHT11_GUARD_MS) {
            dht11_tim3_abort_if_busy();
        }
        uint8_t temp, humi;
        dht11_status_t result = dht11_tim3_try_read(&temp, &humi);
        if (result != DHT11_BUSY) {
            dht_pending = false;
            SNAPSHOT_ENTER();
            obs_dht_valid = (result == DHT11_OK);
            if (result == DHT11_OK) {
                last_dht_valid_ms = now_ms;
                obs_dht_temp = temp;
                obs_dht_humi = humi;
            } else {
                /* Giữ mẫu trước để debug, nhưng không coi là mẫu hợp lệ. */
                obs_dht_last_error = result;
                obs_dht_error_count++;
            }
            SNAPSHOT_EXIT();
        }
    }

    if (dht_init == DHT11_OK && !dht_pending &&
        (uint32_t)(now_ms - last_dht_attempt_ms) >= DHT11_INTERVAL_MS) {
        last_dht_attempt_ms = now_ms;
        dht11_status_t result = dht11_tim3_start();
        if (result == DHT11_OK) {
            dht_pending = true;
        } else {
            obs_dht_valid = false;
            obs_dht_last_error = result;
            obs_dht_error_count++;
        }
    }
}

void app_light_init(void)
{
    i2c_init();
    bh1750_init();
    last_bh1750_attempt_ms = timebase_now_ms();
}

void app_light_poll(bool allow_i2c)
{
    /* Xử lý mẫu đang chờ trước khi gửi lệnh mới. Không lấy
    * now_ms cũ trừ mốc mới hơn vì phép trừ unsigned sẽ quay vòng. */
    uint16_t lux_tmp;
    bh1750_status_t bh_res = allow_i2c ? bh1750_try_read(timebase_now_ms(), &lux_tmp)
                                         : BH1750_BUSY;
    if (bh_res == BH1750_OK) {
        SNAPSHOT_ENTER();
        obs_lux = lux_tmp;
        last_bh1750_valid_ms = timebase_now_ms();
        obs_lux_valid = true;
        SNAPSHOT_EXIT();
    } else if (bh_res == BH1750_ERROR) {
        /* Gửi thành công vẫn có thể lỗi khi nhận hai byte. */
        obs_lux_valid = false;
        obs_bh1750_read_error_count++;
    }

    const uint32_t now_ms = timebase_now_ms();
    /* Chính sách tạm thời: hết hai kỳ không có mẫu mới thì bỏ cờ
    * hợp lệ, giữ số lux cuối để debug. Lỗi giao tiếp hạ cờ ngay. */
    if (obs_lux_valid && (uint32_t)(now_ms - last_bh1750_valid_ms)
            >= 2U * BH1750_SAMPLE_INTERVAL_MS) {
        obs_lux_valid = false;
    }
    if (allow_i2c && (uint32_t)(now_ms - last_bh1750_attempt_ms) >= BH1750_SAMPLE_INTERVAL_MS) {
        /* Kể cả lỗi cũng đợi đến kỳ sau, tránh gửi liên tục. */
        last_bh1750_attempt_ms = now_ms;
        if (bh1750_start_measure() == BH1750_ERROR) {
            obs_lux_valid = false;
            obs_bh1750_start_error_count++;
        }
    }
}
