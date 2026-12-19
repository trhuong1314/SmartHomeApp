/* K2: cấp khung và thời gian giả, kiểm tra cả những lần phải im lặng. */
#include <assert.h>
#include <stdio.h>
#include "stm32f103xb.h"
static GPIO_TypeDef port;
static RCC_TypeDef clocks;
#undef GPIOA
#undef RCC
#define GPIOA (&port)
#define RCC (&clocks)
#include "../../../drivers/keypad.c"

static uint32_t origin;
static unsigned checks;

static void expect(uint32_t ms, uint16_t frame, keypad_event_type_t type, char key)
{
    const keypad_event_t actual = keypad_filter_frame(frame, origin + ms);
    if (actual.type != type || actual.key != key) {
        fprintf(stderr, "t=%lu frame=%04x expected (%d,%d), got (%d,%d)\n",
                (unsigned long)ms, (unsigned)frame, type, key, actual.type, actual.key);
    }
    assert(actual.type == type && actual.key == key);
    ++checks;
}

static void quiet(unsigned first, unsigned last, uint16_t frame)
{
    for (unsigned t = first; t <= last; t += 4U)
        expect(t, frame, KEYPAD_EVENT_NONE, '\0');
}

static void ready(void)
{
    keypad_init();
    quiet(0, 20, 0);
}

static void run_cases(void)
{
    static const char keys[] = "123A456B789C*0#D";
    for (unsigned i = 0; i < 16; ++i) {
        const uint16_t key = (uint16_t)(1U << i);
        ready();
        quiet(24, 40, key);
        quiet(43, 43, key); /* 19 ms chưa đủ */
        expect(44, key, KEYPAD_EVENT_PRESS, keys[i]);
        quiet(48, 60, key);
        quiet(64, 64, 0);
        quiet(68, 80, key); /* Dội nhả sau khi đã nhận. */
        quiet(84, 104, 0);
        quiet(108, 124, key);
        expect(128, key, KEYPAD_EVENT_PRESS, keys[i]);
        quiet(132, 2128, key);
    }
    keypad_init();
    quiet(0, 40, 1); /* Kẹt từ khi bật nguồn. */
    quiet(44, 56, 0);
    quiet(60, 84, 1);
    quiet(88, 108, 0);
    quiet(112, 120, 1);
    quiet(124, 124, 0); /* Dội lúc nhấn, đếm lại từ 128. */
    quiet(128, 144, 1);
    expect(148, 1, KEYPAD_EVENT_PRESS, '1');

    /* Nhiều phím hoặc đổi phím ở các giai đoạn khác nhau. */
    for (unsigned phase = 0; phase < 5; ++phase) {
        ready();
        unsigned t = 24;
        if (phase > 0) {
            quiet(24, 40, 1);
            t = 44;
        }
        if (phase >= 3) {
            expect(t, 1, KEYPAD_EVENT_PRESS, '1');
            t += 4;
        }
        if (phase == 2 || phase == 4) {
            quiet(t, t, 0);
            t += 4;
        }
        expect(t, phase == 0 ? 3 : 2, KEYPAD_EVENT_INVALID, '\0');
        quiet(t+4, t+32, 3);
        quiet(t+36, t+64, 2);
        quiet(t+68, t+88, 0);
        quiet(t+92, t+108, 2);
        expect(t+112, 2, KEYPAD_EVENT_PRESS, '2');
    }

    ready();
    quiet(24, 32, 1);
    expect(44, 1, KEYPAD_EVENT_PRESS, '1'); /* Khoảng cách đúng 12 ms. */
    ready();
    quiet(24, 32, 1);
    quiet(45, 81, 1); /* Cách 13 ms, bỏ ứng viên và đợi nhả. */
    quiet(85, 105, 0);
    quiet(109, 125, 2);
    expect(129, 2, KEYPAD_EVENT_PRESS, '2');
}

int main(void)
{
    const uint32_t starts[] = {0U, UINT32_MAX - 10U, UINT32_MAX - 32U};
    for (unsigned i = 0; i < sizeof starts / sizeof starts[0]; ++i) {
        origin = starts[i];
        run_cases();
    }
    printf("PASS: %u event checks (including ms wrap)\n", checks);
    return 0;
}
