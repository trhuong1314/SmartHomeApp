/** @file app_loop.c
 * @brief Một lượt điều phối độc lập với phần khởi động MCU, có thể thử trên PC.
 */
#include "app.h"

void app_run_once(void)
{
    app_curtain_poll();
    app_door_poll();
    app_gas_poll();

    /* I2C có thể giữ CPU lâu hơn hạn ADC. Vẫn kiểm tra tuổi mẫu lux. */
    app_light_poll(!app_gas_adc_pending());
    /* RC522 tạm ngưng: if (!app_gas_adc_pending()) app_door_scan(); */
    app_dht_poll();
    app_led_poll();
    app_uart_poll();
    app_display_poll(!app_gas_adc_pending());
}
