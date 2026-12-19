/** @file timebase_us.c
 * @brief Cài đặt đo thời gian ngắn bằng DWT Cycle Counter.
 */
#include "timebase_us.h"
#include "stm32f103xb.h"

#define DWT_PROBE_ITERATIONS 64U
#define US_PER_SECOND 1000000UL

/* Số chu kỳ lõi trong 1 micro-giây (VD: 8MHz -> 8 chu kỳ/us) */
static uint32_t cycles_per_us = 0U;
static bool timebase_ready = false;

bool timebase_us_init(uint32_t core_clock_hz)
{
    timebase_ready = false;
    cycles_per_us = 0U;

    /* 1. Kiểm tra clock: khác 0 và chia hết cho 1 MHz để đổi us nguyên. */
    if (core_clock_hz == 0U || (core_clock_hz % US_PER_SECOND) != 0UL) {
        return false;
    }
    uint32_t new_cycles_per_us = core_clock_hz / US_PER_SECOND;

    /* 2. Bật quyền truy cập khối trace (TRCENA). */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;

    /* 3. Kiểm tra chip có bộ đếm chu kỳ hay không (bit NOCYCCNT chỉ đọc). */
    if ((DWT->CTRL & DWT_CTRL_NOCYCCNT_Msk) != 0U) {
        return false;
    }

    /* SỬA: giữ mốc của người dùng DWT khác, chỉ cần hiệu hai lần đọc. */
    const bool was_enabled = (DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) != 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    /* 5. Kiểm tra tiến triển có giới hạn (không chờ vô hạn). */
    uint32_t first = DWT->CYCCNT;
    for (uint32_t i = 0U; i < DWT_PROBE_ITERATIONS; ++i) {
        __NOP();
    }
    uint32_t second = DWT->CYCCNT;

    if (second == first) {
        /* SỬA: chỉ hoàn tác nếu chính hàm này vừa bật bộ đếm. */
        if (!was_enabled) {
            DWT->CTRL &= ~DWT_CTRL_CYCCNTENA_Msk;
        }
        return false;
    }

    cycles_per_us = new_cycles_per_us;
    timebase_ready = true;
    return true;
}

uint32_t timebase_cycles_now(void)
{
    return DWT->CYCCNT;
}

uint32_t timebase_cycles_elapsed(uint32_t start, uint32_t end)
{
    /* Phép trừ unsigned tự xử lý quay vòng 32-bit. */
    return (uint32_t)(end - start);
}

uint32_t timebase_us_elapsed(uint32_t start_cycles, uint32_t end_cycles)
{
    if (!timebase_ready || cycles_per_us == 0U) {
        return 0U;
    }

    /* Trừ thô trước rồi mới chia để không mất phần dư khi quay vòng. */
    uint32_t delta_cycles = timebase_cycles_elapsed(start_cycles, end_cycles);
    return delta_cycles / cycles_per_us;
}
