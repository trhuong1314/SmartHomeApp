/** @file app_gas.c
 * @brief Lịch đo MQ-2, phục hồi ADC và điều khiển tải theo gas_alarm.
 */
#include "app.h"
#include "app_sync.h"
#include "clock_ms.h"
#include "adc.h"
#include "gas_alarm.h"
#include "alarm_io.h"

#define ADC_SAMPLE_INTERVAL_MS      100UL   // Chu kỳ đo ADC
#define ADC_RETRY_INTERVAL_MS       1000UL  // chờ 1 giây trước khi khởi động lại
#define ADC_MAX_RETRY_COUNT         3UL    /* Liên tiếp, xóa sau một mẫu tốt. */
#define GAS_MAX_GAP_MS              250UL
#if GAS_MAX_GAP_MS <= ADC_SAMPLE_INTERVAL_MS
#error "GAS_MAX_GAP_MS must exceed ADC_SAMPLE_INTERVAL_MS"
#endif

/* G3: bộ số thử cho mô hình, chưa hiệu chuẩn MQ-2 trên PCB.
 * 30 s chỉ để quan sát pha warmup, không bảo đảm cảm biến đã ổn định. */
static const gas_config_t gas_config = {
    .high_raw = 2000U, .low_raw = 1800U,
    .warmup_ms = 30000UL, .max_gap_ms = GAS_MAX_GAP_MS,
    .trigger_ms = 1000UL, .clear_ms = 2000UL
};

typedef enum {
    ADC_INIT = 0,
    ADC_READY,
    ADC_WAIT_RESULT,
    ADC_RETRY_WAIT,
    ADC_DISABLED
} adc_app_status_t;

static uint32_t adc_pclk2_hz;
static gas_alarm_t gas_ctx;
static bool gas_init_ok;
static volatile bool alarm_active;
static volatile gas_state_t obs_gas_state;
static volatile gas_sensor_state_t obs_gas_sensor;

static adc_app_status_t adc_app_state;
static uint32_t adc_last_start_ms;
static uint32_t adc_retry_start_ms;
static uint32_t adc_retry_count;
static volatile uint16_t adc_last_raw;
static volatile uint32_t adc_sample_count;
static volatile uint32_t adc_error_count;
static volatile adc_status_t adc_last_error;
static volatile bool obs_gas_sample_valid;
static volatile uint32_t adc_last_sample_ms;

bool app_gas_alarm_active(void)
{
    return alarm_active;
}

void app_gas_status(bt_status_t *out, uint32_t now_ms)
{
    /* Gas có ưu tiên cao nhất. Chặn chuyển task trong lúc đọc nhiều trường. */
    SNAPSHOT_ENTER();
    out->alarm = alarm_active;
    out->gas_valid = obs_gas_sample_valid && obs_gas_sensor == GAS_SENSOR_READY &&
                     now_ms - adc_last_sample_ms < GAS_MAX_GAP_MS;
    out->gas_raw = adc_last_raw;
    SNAPSHOT_EXIT();
}

void app_gas_init(uint32_t pclk2_hz)
{
    alarm_io_init();
    adc_pclk2_hz = pclk2_hz;
    const uint32_t now_ms = timebase_now_ms();
    gas_init_ok = gas_alarm_init_config(&gas_ctx, &gas_config, now_ms);
    obs_gas_state = gas_ctx.current_state;
    obs_gas_sensor = gas_ctx.sensor_state;
    adc_status_t adc_init_res = adc_init_start(adc_pclk2_hz, now_ms);
    if (adc_init_res == ADC_BUSY) {
        adc_app_state = ADC_INIT;
    } else {
        adc_error_count++;
        adc_last_error = adc_init_res;
        adc_app_state = ADC_DISABLED;
    }
}

bool app_gas_adc_pending(void)
{
    return adc_app_state == ADC_WAIT_RESULT || adc_app_state == ADC_INIT;
}

static gas_event_t poll_adc(uint32_t now_ms, uint16_t *raw)
{
    gas_event_t gas_event = GAS_TICK;
    adc_status_t adc_result = ADC_BUSY;
    switch (adc_app_state) {
    case ADC_INIT:
        adc_result = adc_init_poll(now_ms);
        if (adc_result == ADC_OK) {
            adc_app_state = ADC_READY;
            adc_last_start_ms = now_ms;
        }
        break;
    case ADC_READY:
        if ((uint32_t)(now_ms - adc_last_start_ms) >= ADC_SAMPLE_INTERVAL_MS) {
            adc_result = adc_start(now_ms);
            if (adc_result == ADC_OK) {
                adc_last_start_ms = now_ms;
                adc_app_state = ADC_WAIT_RESULT;
            } else if (adc_result == ADC_BUSY) {
                /* READY của app lệch với trạng thái driver. */
                adc_result = ADC_NOT_READY;
            }
        }
        break;
    case ADC_WAIT_RESULT:
        adc_result = adc_try_read(now_ms, raw);
        if (adc_result == ADC_OK) {
            gas_event = GAS_SAMPLE;
            adc_last_raw = *raw;
            adc_sample_count++;
            adc_last_sample_ms = now_ms;
            adc_retry_count = 0U;
            adc_app_state = ADC_READY;
        }
        break;
    case ADC_RETRY_WAIT:
        if ((uint32_t)(now_ms - adc_retry_start_ms) >= ADC_RETRY_INTERVAL_MS) {
            adc_retry_count++;
            adc_result = adc_init_start(adc_pclk2_hz, now_ms);
            if (adc_result == ADC_BUSY) {
                adc_app_state = ADC_INIT;
            }
        }
        break;
    case ADC_DISABLED:
        gas_event = GAS_ERROR;
        break;
    default:
        adc_result = ADC_NOT_READY;
        break;
    }

    /* Gộp nhánh lỗi, không tự tắt báo động khi mất ADC. */
    if (adc_result != ADC_BUSY && adc_result != ADC_OK) {
        adc_last_error = adc_result;
        adc_error_count++;
        gas_event = GAS_ERROR;
        if (adc_result == ADC_TIMEOUT && adc_retry_count < ADC_MAX_RETRY_COUNT) {
            adc_retry_start_ms = now_ms;
            adc_app_state = ADC_RETRY_WAIT;
        } else {
            adc_app_state = ADC_DISABLED;
        }
    }
    return gas_event;
}

void app_gas_poll(void)
{
    const uint32_t now_ms = timebase_now_ms();
    uint16_t raw_tmp = 0U;
    const gas_event_t gas_event = poll_adc(now_ms, &raw_tmp);
    /* Không xử lý lại raw cũ. TICK vẫn kiểm tra hạn khi chờ retry. */
    if (gas_init_ok) {
        const gas_status_t gas = gas_alarm_step(&gas_ctx, gas_event, raw_tmp, now_ms);
        obs_gas_state = gas.alarm_state;
        obs_gas_sensor = gas.sensor_state;
        obs_gas_sample_valid = gas.sample_valid;
        /* CLEAR_PENDING vẫn là báo động cho tới khi đủ chuỗi mẫu thấp. */
        const bool requested = gas.alarm_state == GAS_STATE_ALARM ||
                               gas.alarm_state == GAS_STATE_CLEAR_PENDING;
        if (requested != alarm_active) {
            alarm_io_set_buzzer(requested);
            alarm_io_set_fan(requested);
            alarm_active = requested;
        }
    }
}
