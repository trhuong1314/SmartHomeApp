/** @file app_local.c
 * @brief Theo dõi LED báo hoạt động.
 */
#include "app.h"
#include "clock_ms.h"
#include "led.h"

#define LED_INTERVAL_MS 500UL

static uint32_t last_toggle_ms;
static uint8_t led_is_on;

void app_local_init(void)
{
    last_toggle_ms = timebase_now_ms();
}

void app_led_poll(void)
{
    const uint32_t now_ms = timebase_now_ms();
    if ((uint32_t)(now_ms - last_toggle_ms) >= LED_INTERVAL_MS) {
        if (led_is_on) {
            led_off();
            led_is_on = 0U;
        } else {
            led_on();
            led_is_on = 1U;
        }
        /* Không đổi LED dồn khi vòng lặp trễ nhiều chu kỳ. */
        last_toggle_ms = now_ms;
    }
}
