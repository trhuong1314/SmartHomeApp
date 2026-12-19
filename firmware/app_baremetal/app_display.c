/** @file app_display.c
 * @brief Lấy bản chụp định kỳ, hoãn giao dịch khi ADC đang chờ.
 */
#include "app.h"
#include "clock_ms.h"
#include "display.h"

#define DISPLAY_PERIOD_MS 200U
static uint32_t last_render;
static uint32_t last_service;
static bool last_alarm;
static lcd_screen_t screen;
static volatile lcd_status_t obs_lcd;

void app_display_init(uint32_t pclk_hz)
{
    const uint32_t now = timebase_now_ms();
    (void)i2c2_init(pclk_hz);
    lcd2004_init(now);
    last_render = now - DISPLAY_PERIOD_MS;
    last_service = now;
}

void app_display_poll(bool allow_bus)
{
    const uint32_t now = timebase_now_ms();
    if (now - last_render >= DISPLAY_PERIOD_MS || last_alarm != app_gas_alarm_active()) {
        bt_status_t state = {.lock = app_door_status()};
        app_environment_status(&state, now);
        app_gas_status(&state, now);
        app_curtain_status(&state);
        display_render(&screen, &state);
        last_render = now;
        last_alarm = state.alarm;
    }
    if (allow_bus && now != last_service) {
        last_service = now;
        lcd2004_poll(now, &screen);
        obs_lcd = lcd2004_status();
    }
}
