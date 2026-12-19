/** @file main.c
 * @brief Khởi động và điều phối vòng lặp bare-metal.
 */
#include "app.h"
#include "led.h"
#include "stepper_tim.h"
#include "stm32f103xb.h"
#include "timebase.h"
#include "timebase_us.h"

/* Cấu hình hiện tại dùng HSI 8 MHz, APB2 chia 1. */
#define PCLK2_HZ 8000000UL

static volatile bool obs_dwt_ready; /* DWT chỉ dùng đo hiệu năng. */

/* PPRE1 chia 1: clock TIM2–4 = PCLK1. Chia từ 2 trở lên: clock TIM2–4 = 2 × PCLK1.
 * SystemCoreClock phải phản ánh HCLK thực tại lúc khởi tạo. */
static uint32_t apb1_timer_hz(void)
{
    switch (RCC->CFGR & RCC_CFGR_PPRE1) {
    case RCC_CFGR_PPRE1_DIV16: return SystemCoreClock / 8U;
    case RCC_CFGR_PPRE1_DIV8:  return SystemCoreClock / 4U;
    case RCC_CFGR_PPRE1_DIV4:  return SystemCoreClock / 2U;
    default:                   return SystemCoreClock; /* Chia 1 hoặc 2. */
    }
}

int main(void)
{
    /* Hạ các ngõ vào ULN2003 ngay cả khi khởi tạo SysTick thất bại. */
    stepper_gpio_init();
    led_init();
    if (!timebase_init(SystemCoreClock)) {
        /* Dừng lỗi có chủ ý vì các hạn thời gian đều cần tick. */
        for (;;) {
            __WFI();
        }
    }

    const uint32_t timer_hz = apb1_timer_hz();
    app_uart_init(PCLK2_HZ);
    app_local_init();
    app_curtain_init(timer_hz);
    app_gas_init(PCLK2_HZ);
    obs_dwt_ready = timebase_us_init(SystemCoreClock);
    app_dht_init(timer_hz);
    app_door_init(timer_hz);
    app_light_init();
    app_display_init(SystemCoreClock); /* PPRE1 chia 1. */

    for (;;) {
        app_run_once();
    }
}
