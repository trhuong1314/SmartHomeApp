/* S3: thử API micro giây bằng thanh ghi giả, không mô phỏng dạng sóng. */
#include <assert.h>
#include <stdio.h>
#include "stm32f103xb.h"
#include "keypad_lock.h"
static GPIO_TypeDef port;
static RCC_TypeDef clocks;
static TIM_TypeDef timer;
#undef GPIOB
#undef RCC
#undef TIM4
#define GPIOB (&port)
#define RCC (&clocks)
#define TIM4 (&timer)
#include "../../../drivers/servo.c"

int main(void)
{
    port.CRH = 0x12345678U;
    servo_config_t cfg = {8000000U, 20000U, 1000U, 2000U};
    uint16_t psc = 11, arr = 22;
    assert(servo_set_pulse_us(1500) == SERVO_NOT_INITIALIZED);
    assert(keypad_lock_init(0) == LOCK_STATE_FAULT);
    assert(compute_timebase(&cfg, NULL, &arr) == SERVO_INVALID_ARG);
    assert(compute_timebase(&cfg, &psc, NULL) == SERVO_INVALID_ARG);
    assert(compute_timebase(&cfg, &psc, &psc) == SERVO_INVALID_ARG);
    assert(servo_init_config(NULL) == SERVO_INVALID_ARG);
    const uint32_t invalid_clocks[] = {0, 999999, 8500000, 73000000, UINT32_MAX};
    for (unsigned i=0; i<sizeof invalid_clocks / sizeof invalid_clocks[0]; ++i) {
        servo_config_t bad = cfg;
        bad.timer_hz = invalid_clocks[i];
        assert(compute_timebase(&bad, &psc, &arr) == SERVO_INVALID_CLOCK);
        assert(servo_init_config(&bad) == SERVO_INVALID_CLOCK);
    }
    servo_config_t invalid[] = {cfg,cfg,cfg,cfg,cfg,cfg};
    invalid[0].period_us = 0;
    invalid[1].period_us = 65537;
    invalid[2].min_us = 0;
    invalid[3].min_us = 2000;
    invalid[4].min_us = 2001;
    invalid[5].max_us = 20000;
    for (unsigned i=0; i<sizeof invalid / sizeof invalid[0]; ++i) {
        assert(compute_timebase(&invalid[i], &psc, &arr) == SERVO_INVALID_ARG);
        assert(servo_init_config(&invalid[i]) == SERVO_INVALID_ARG);
    }
    assert(psc == 11 && arr == 22 && port.CRH == 0x12345678U && clocks.APB1ENR == 0);
    servo_config_t edge = cfg;
    edge.period_us = 65536U;
    for (uint32_t mhz = 1U; mhz <= 72U; ++mhz) {
        edge.timer_hz = mhz * 1000000U;
        assert(compute_timebase(&edge, &psc, &arr) == SERVO_OK);
        assert(psc == mhz-1U && arr == UINT16_MAX);
    }
    assert(servo_init_config(&cfg) == SERVO_OK);
    assert(port.CRH == 0x1234567AU);
    assert(clocks.APB2ENR & RCC_APB2ENR_IOPBEN);
    assert(clocks.APB1ENR & RCC_APB1ENR_TIM4EN);
    assert(!(clocks.APB1RSTR & RCC_APB1RSTR_TIM4RST));
    assert(timer.PSC == 7 && timer.ARR == 19999);
    assert(timer.CCMR2 == 0x68U && timer.CCER == 0x100U);
    assert(timer.CR1 == 0x81U && timer.EGR == TIM_EGR_UG && timer.SR == 0U);
    assert(timer.CCR3 == 0);
    cfg.max_us = 0; /* Đổi biến bên ngoài không được làm hỏng cấu hình đã sao chép. */
    for (int32_t us = 1000; us <= 2000; ++us) {
        assert(servo_set_pulse_us(us) == SERVO_OK);
        assert(timer.CCR3 == (uint32_t)us);
    }
    assert(servo_init_config(&cfg) == SERVO_INVALID_ARG);
    const int32_t bad_us[] = {INT32_MIN, -1, 0, 300, 999, 2001, INT32_MAX};
    for (unsigned i=0; i<sizeof bad_us / sizeof bad_us[0]; ++i) {
        assert(servo_set_pulse_us(bad_us[i]) == SERVO_INVALID_ARG);
        assert(timer.CCR3 == 2000);
    }
    assert(keypad_lock_init(0U) == LOCK_STATE_LOCKED);
    assert(timer.CCR3 == 1000);
    uint32_t ms = 0;
    for (const char *key = "1234#"; *key; ++key) {
        ms += 100U;
        keypad_lock_update_event((keypad_event_t){KEYPAD_EVENT_PRESS, *key}, ms);
    }
    assert(timer.CCR3 == 1500);
    const keypad_event_t none = {KEYPAD_EVENT_NONE, 0};
    keypad_lock_update_event(none, ms + 4999U);
    assert(timer.CCR3 == 1500);
    keypad_lock_update_event(none, ms + 5000U);
    assert(timer.CCR3 == 1000);
    puts("PASS: clock, register writes, 1001 pulses, rejected inputs, lock -> unlock -> lock");
    return 0;
}
