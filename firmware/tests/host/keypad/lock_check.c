/* K3 và K4 trên PC. Giả lập thanh ghi GPIO và ghi nhận mọi lệnh servo. */
#include <assert.h>
#include <stdio.h>
#include "stm32f103xb.h"
#include "keypad_lock.h"
#include "servo.h"
static GPIO_TypeDef port;
static RCC_TypeDef clocks;
#undef GPIOA
#undef RCC
#define GPIOA (&port)
#define RCC (&clocks)
#include "../../../drivers/keypad.c"

static unsigned commands;
static int32_t pulse_us;
static bool reject;
static uint32_t tick;

servo_status_t servo_set_pulse_us(int32_t value)
{
    ++commands;
    if (reject) return SERVO_INVALID_ARG;
    pulse_us = value;
    return SERVO_OK;
}

static void start(uint32_t now)
{
    tick = now;
    commands = 0;
    keypad_init();
    keypad_lock_init(now);
    assert(commands == 1 && pulse_us == 1000);
}

static void send_event(keypad_event_type_t type, char ch)
{
    const keypad_event_t event = {type, ch};
    const lock_state_t state = keypad_lock_update_event(event, tick);
    assert(state == keypad_lock_get_state());
}

static void type_keys(const char *keys)
{
    while (*keys) {
        tick += 100U;
        send_event(KEYPAD_EVENT_PRESS, *keys++);
    }
}

static void check_state(bool open)
{
    assert(keypad_lock_get_state() == (open ? LOCK_STATE_UNLOCKED : LOCK_STATE_LOCKED));
    assert(pulse_us == (open ? 1500 : 1000));
    assert(commands == (open ? 2U : 1U));
}

static void check_pin(uint32_t base)
{
    static const char *bad[] = {"123#", "12034#", "12345#", "12*34#", "1234A#",
                                "123451234#", "#", "4321#", "0000#", "1234D#"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        start(base);
        type_keys(bad[i]);
        check_state(false);
        type_keys("1234#");
        check_state(true);
    }
    start(base);
    type_keys("12*1234#");
    check_state(true);
    tick += 4999U;
    send_event(KEYPAD_EVENT_PRESS, '1');
    check_state(true);
    ++tick;
    send_event(KEYPAD_EVENT_PRESS, '1');
    assert(commands == 3U && pulse_us == 1000);
    type_keys("234#");
    assert(commands == 3U && keypad_lock_get_state() == LOCK_STATE_LOCKED);

    const unsigned pause[] = {9999U, 10000U, 11000U, 60000U};
    for (size_t i = 0; i < sizeof pause / sizeof pause[0]; ++i) {
        start(base);
        type_keys("12");
        tick += 5000U;
        send_event(KEYPAD_EVENT_NONE, '\0');
        tick += pause[i] - 5000U;
        send_event(KEYPAD_EVENT_PRESS, '3');
        type_keys("4#");
        check_state(pause[i] < 10000U);
    }
    start(base);
    type_keys("12");
    send_event(KEYPAD_EVENT_INVALID, '\0');
    type_keys("1234#");
    check_state(false);
    send_event((keypad_event_type_t)99, '0');
    type_keys("1234#");
    check_state(false);
    type_keys("12");
    send_event(KEYPAD_EVENT_GAP, '\0');
    type_keys("34#");
    check_state(false);
}

/* Đọc hàng theo chính lệnh BSRR, không dùng biến nội bộ của bộ quét. */
static keypad_event_type_t step(uint16_t mask)
{
    unsigned row = 0;
    while (row < 4 && (port.BSRR >> 16) != (1U << row)) ++row;
    assert(row < 4);
    port.IDR = ~(((mask >> (4U * row)) & 15U) << 4U);
    const keypad_event_t event = keypad_poll(++tick);
    keypad_lock_update_event(event, tick);
    return event.type;
}

static void hold(uint16_t mask, unsigned ms)
{
    while (ms--) step(mask);
}

static void press(uint16_t mask)
{
    hold(mask, 40);
    hold(0, 40);
}

static void check_path(uint32_t base)
{
    enum { ONE = 1, TWO = 2, THREE = 4, FOUR = 16, HASH = 1 << 14 };
    start(base);
    hold(0, 40);
    press(ONE);
    press(TWO);
    hold(THREE, 2);
    tick += 13U;
    assert(step(THREE) == KEYPAD_EVENT_GAP);
    assert(port.BSRR == 0x1000EU);
    hold(0, 40);
    press(THREE);
    press(FOUR);
    press(HASH);
    check_state(false);
    press(ONE | TWO);
    press(ONE); press(TWO); press(THREE); press(FOUR); press(HASH);
    check_state(false);
    press(ONE); press(TWO); press(THREE); press(FOUR);
    for (unsigned i = 0; i < 40 && pulse_us == 1000; ++i) step(HASH);
    check_state(true);
    hold(0, 4999U);
    check_state(true);
    step(0);
    assert(commands == 3 && pulse_us == 1000);
    hold(0, 100);
    assert(commands == 3);
}

static void check_faults(void)
{
    reject = true;
    assert(keypad_lock_init(0) == LOCK_STATE_FAULT);
    reject = false;
    start(0);
    reject = true;
    type_keys("1234#");
    assert(keypad_lock_get_state() == LOCK_STATE_FAULT && pulse_us == 1000);
    reject = false;
    start(0);
    type_keys("1234#");
    reject = true;
    tick += 5000U;
    send_event(KEYPAD_EVENT_NONE, 0);
    assert(keypad_lock_get_state() == LOCK_STATE_FAULT && pulse_us == 1500);
    type_keys("1234#");
    assert(commands == 3);
    reject = false;
    start(0);
}

int main(void)
{
    start(0U);
    type_keys("12");
    assert(keypad_lock_close() == LOCK_STATE_LOCKED);
    type_keys("34#");
    assert(keypad_lock_get_state() == LOCK_STATE_LOCKED);
    type_keys("1234#");
    assert(keypad_lock_close() == LOCK_STATE_LOCKED && pulse_us == 1000);
    check_faults();
    const uint32_t bases[] = {0U, UINT32_MAX - 200U, UINT32_MAX - 2000U};
    for (size_t i = 0; i < sizeof bases / sizeof bases[0]; ++i) {
        check_pin(bases[i]);
        check_path(bases[i]);
    }
    puts("PASS: K3 PIN, timeouts, K4 GPIO to servo, lost frames, wrap");
    return 0;
}
