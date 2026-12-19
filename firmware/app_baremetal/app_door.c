/** @file app_door.c
 * @brief Đọc thẻ tại chỗ, giữ quyền quyết định và điều khiển servo tại STM32.
 */
#include "app.h"
#include "clock_ms.h"
#include "door_cards.h"
#include "servo.h"
#include <string.h>

#define LOCK_US 1000U
#define UNLOCK_US 1500U
#define UNLOCK_MS 5000U

enum door_state { LOCKED, UNLOCKED, SERVO_FAULT };
static enum door_state state;
static uint32_t unlocked_at, last_reader_ms;
static uint8_t empty_scans;
static bool card_latched;
static volatile rc522_uid_t obs_last_uid; /* Xem qua SWD, không phát UID lên Wi-Fi. */
static volatile rc522_result_t obs_reader_result;
static volatile uint32_t obs_reader_errors;

static bool set_locked(bool locked)
{
    if (servo_set_pulse_us(locked ? LOCK_US : UNLOCK_US)!=SERVO_OK) {
        state=SERVO_FAULT;
        return false;
    }
    state=locked ? LOCKED : UNLOCKED;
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

void app_door_scan(void)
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
        if (empty_scans<2U && ++empty_scans==2U) card_latched=false;
        return;
    }
    empty_scans=0;
    obs_last_uid=uid;
    if (card_latched) return;
    card_latched=true;
    if (state!=LOCKED) return;
    for (unsigned i=0;door_cards[i].length;i++) {
        if (uid.length==door_cards[i].length &&
            !memcmp(uid.bytes,door_cards[i].bytes,uid.length)) {
            if (set_locked(false)) unlocked_at=timebase_now_ms();
            return;
        }
    }
}
