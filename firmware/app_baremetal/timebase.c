/*
 * timebase.c
 *
 *  Created on: 10 thg 11, 2026
 *      Author: truong
 */
#include "timebase.h"
#include "stm32f103xb.h"

#define TIMEBASE_TICK_HZ 1000U

/* ISR ghi, main đọc; chỉ file này được truy cập trực tiếp. */
static volatile uint32_t tick_ms;

bool timebase_init(uint32_t core_clock_hz)
{
    /* Clock phải cho phép tạo tick đúng 1 ms, không làm tròn. */
    if ((core_clock_hz < TIMEBASE_TICK_HZ) ||
        ((core_clock_hz % TIMEBASE_TICK_HZ) != 0U)) {
        return false;
    }

	uint32_t reload_val = (core_clock_hz / TIMEBASE_TICK_HZ) - 1U;

    /* LOAD có 24 bit; LOAD = 0 không tạo ngắt định kỳ. */
    if ((reload_val == 0U) || (reload_val > SysTick_LOAD_RELOAD_Msk)) {
        return false;
    }

    /* Tắt SysTick trong lúc cấu hình. */
	SysTick->CTRL = 0U;

    /* Khởi tạo mốc và bộ đếm phần cứng. */
	tick_ms = 0U;
	SysTick->LOAD = reload_val;
	SysTick->VAL = 0U; /* Ghi VAL xóa bộ đếm và COUNTFLAG. */

    /* Đặt mức ưu tiên thấp nhất (15) bằng hàm CMSIS. */
	NVIC_SetPriority(SysTick_IRQn, (1UL << __NVIC_PRIO_BITS) - 1UL);

    /* Chọn HCLK, bật ngắt và bộ đếm. */
	SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |	// Dùng clock lõi AHB
					SysTick_CTRL_TICKINT_Msk |		// Bật ngắt khi về 0
					SysTick_CTRL_ENABLE_Msk;		// Bật bộ đếm

	return true;
}

uint32_t timebase_now_ms(void)
{
    /* Đọc một lần biến dùng chung với ISR. */
	return tick_ms;
}

void SysTick_Handler(void)
{
    /* ISR chỉ cập nhật mốc thời gian. */
	tick_ms++;
}

