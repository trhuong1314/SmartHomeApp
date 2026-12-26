/** @file app_door.c
 * @brief Điều khiển servo cửa từ lệnh app và tự khóa sau 5 giây.
 */
#include "app.h"
#include "clock_ms.h"
#include "servo.h"

#if 0 /* RFID tạm ngưng trong bản điều khiển bằng app. */
#include "door_cards.h"
#include <string.h>
#endif

#define LOCK_US 1000U
#define UNLOCK_US 1500U
#define UNLOCK_MS 5000U

enum door_state { LOCKED, UNLOCKED, SERVO_FAULT };
static enum door_state state;
static uint32_t unlocked_at;

#if 0 /* Trạng thái quét RC522 giữ lại để khôi phục sau. */
#define CARD_REQUEST_MS 50U
static uint32_t last_reader_ms;
static uint8_t empty_scans;
static bool card_latched;
/* Chỉ luồng đọc thẻ sở hữu yêu cầu này. */
static bool card_request_pending;
static uint32_t card_request_at;
static volatile rc522_uid_t obs_last_uid; /* Xem qua SWD, không phát UID lên Wi-Fi. */
static volatile rc522_result_t obs_reader_result;
static volatile uint32_t obs_reader_errors;
#endif

static bool set_locked(bool locked)
{
    if (servo_set_pulse_us(locked ? LOCK_US : UNLOCK_US)!=SERVO_OK) {
        state=SERVO_FAULT;
        return false;
    }
    state=locked ? LOCKED : UNLOCKED;
    return true;
}

bool app_door_open(void)
{
    if (state == UNLOCKED) return true; /* Giữ nguyên hạn tự khóa. */
    if (state != LOCKED || !set_locked(false)) return false;
    unlocked_at = timebase_now_ms();
    return true;
}

bool app_door_close(void) { return set_locked(true); }

const char *app_door_status(void)
{
    return state==LOCKED ? "ON" : state==UNLOCKED ? "OFF" : "FAULT";
}

void app_door_init(uint32_t timer_hz)
{
    const servo_config_t cfg={
        .timer_hz=timer_hz,.period_us=20000U,.min_us=1000U,.max_us=2000U
    };
    state=SERVO_FAULT;
    if (servo_init_config(&cfg)==SERVO_OK) (void)set_locked(true);
}

void app_door_poll(void)
{
    if (state==UNLOCKED && timebase_now_ms()-unlocked_at>=UNLOCK_MS)
        (void)set_locked(true);
}

#if 0 /* Luồng đọc RC522 được lưu lại, không chạy trong bản này. */
void app_door_reader_poll(void)
{
    uint32_t now=timebase_now_ms();
    if (now==last_reader_ms) return;
    last_reader_ms=now;
    rc522_uid_t uid;
    rc522_result_t r=rc522_poll(now,&uid);
    if (r==RC522_PENDING) return;
    obs_reader_result=r;
    if (r==RC522_ERROR) { ++obs_reader_errors; empty_scans=0; return; }
    if (r==RC522_EMPTY) {
        if (empty_scans<2U && ++empty_scans==2U) {
            card_latched=false;
            card_request_pending=false;
        }
        return;
    }
    empty_scans=0;
    obs_last_uid=uid;
    if (card_latched) return;
    card_latched=true;
    for (unsigned i=0;door_cards[i].length;i++) {
        if (uid.length==door_cards[i].length &&
            !memcmp(uid.bytes,door_cards[i].bytes,uid.length)) {
            card_request_at=timebase_now_ms();
            card_request_pending=true;
            return;
        }
    }
}

bool app_door_card_pending(void)
{
    if (card_request_pending &&
        timebase_now_ms()-card_request_at>=CARD_REQUEST_MS)
        card_request_pending=false;
    return card_request_pending;
}

void app_door_apply_card(void)
{
    /* Kiểm tra lại hạn và trạng thái sau khi đã lấy mutex ở bản RTOS. */
    if (!app_door_card_pending()) return;
    card_request_pending=false;
    if (state==LOCKED && set_locked(false)) unlocked_at=timebase_now_ms();
}

void app_door_scan(void)
{
    app_door_reader_poll();
    app_door_apply_card();
}
#endif
