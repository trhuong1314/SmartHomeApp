#include "mock_stepper.h"
static void test_timer(void)
{
    clocks.APB1ENR = RCC_APB1ENR_TIM3EN;
    assert(!stepper_tim_init(0U, 5000U));
    assert(!stepper_tim_init(8500000U, 5000U));
    assert(!stepper_tim_init(8000000U, 0U));
    assert(!stepper_tim_init(8000000U, 1U));
    assert(!stepper_tim_init(8000000U, 65537U));
    assert(disabled == 0U && clocks.APB1ENR == RCC_APB1ENR_TIM3EN);
    timer.CR1 = TIM_CR1_CEN;
    timer.DIER = TIM_DIER_UIE;
    timer.SR = TIM_SR_UIF;
    assert(stepper_tim_init(8000000U, 5000U));
    assert(clocks.APB1ENR == (RCC_APB1ENR_TIM2EN | RCC_APB1ENR_TIM3EN));
    assert(timer.PSC == 7U && timer.ARR == 4999U);
    assert(timer.CR1 == TIM_CR1_URS && timer.DIER == 0U);
    assert(timer.SR == 0U && timer.EGR == TIM_EGR_UG);
    assert(disabled == 1U && cleared == 1U && priority == 7U);
    assert(stepper_tim_init(72000000U, 65536U));
    assert(timer.PSC == 71U && timer.ARR == 65535U);
    assert(stepper_tim_init(1000000U, 2U));
    assert(timer.PSC == 0U && timer.ARR == 1U);
}

static void test_phases(void)
{
    stepper_phase_t table[8];
    const uint8_t mask[] = {1,3,2,6,4,12,8,9};
    unsigned valid = 0;
    for (unsigned n = 0; n < 256U; ++n) {
        uint8_t pins[4];
        for (unsigned c = 0; c < 4U; ++c) {
            pins[c] = 1U + ((n >> (2U * c)) & 3U);
        }
        if (!stepper_build_phases(pins, table)) continue;
        ++valid;
        for (unsigned i = 0; i < 8U; ++i) {
            uint32_t a = table[i].port_a, b = table[i].port_b;
            assert(((a >> 16) ^ (a & 0xFFFFU)) == 0x8000U);
            assert(((b >> 16) ^ (b & 0xFFFFU)) == 0x38U);
            assert(!(a & (a >> 16)) && !(b & (b >> 16)));
            for (unsigned c = 0; c < 4U; ++c) {
                uint32_t level = pins[c] == 4U ? a >> 15 : b >> (6U - pins[c]);
                assert((level & 1U) == ((mask[i] >> c) & 1U));
            }
        }
    }
    assert(valid == 24U);
    assert(!stepper_build_phases((uint8_t[]){0,2,3,4}, table));
    assert(!stepper_build_phases((uint8_t[]){1,2,3,5}, table));
    assert(!stepper_build_phases(NULL, table));
}

int main(void)
{
    /* Giá trị mong đợi tính theo số chân, độc lập với macro driver. */
    const uint32_t patterns[] = {0U, 0x44444444U, 0xFFFFFFFFU, 0xA5C39678U};
    for (unsigned i = 0; i < sizeof patterns / sizeof patterns[0]; ++i) {
        for (unsigned swj = 0; swj < 8U; ++swj) {
            const uint32_t x = patterns[i];
            const uint32_t other = x & 0x000003FFU;
            clocks.APB2ENR = RCC_APB2ENR_USART1EN;
            clocks.APB1ENR = 0U;
            remaps.MAPR = other | (swj << 24);
            port_a.CRH = port_a.CRL = port_b.CRL = port_b.CRH = x;
            port_a.BSRR = port_b.BSRR = 0xFFFFFFFFU;
            stepper_gpio_init();
            assert(clocks.APB2ENR == (RCC_APB2ENR_USART1EN | 0x0DU));
            assert(clocks.APB1ENR == 0U);
            assert(remaps.MAPR == (other | 0x02000000U));
            assert(port_a.BSRR == 0x80000000U);
            assert(port_b.BSRR == 0x00380000U);
            assert(port_a.CRH == ((x & 0x0FFFFFFFU) | 0x20000000U));
            assert(port_b.CRL == ((x & 0xFF000FFFU) | 0x00222000U));
            assert(port_a.CRL == x && port_b.CRH == x);
        }
    }
    puts("PASS: H4 GPIO, SWD, 32 register cases");
    test_timer();
    test_phases();
    assert(!stepper_start(STEP_UP, 1U));
    assert(!stepper_configure((uint8_t[]){1,1,2,4}, true));
    assert(stepper_configure((uint8_t[]){1,2,3,4}, true));
    assert(!stepper_start(STEP_DOWN, 0U));
    irq_mask = 1U;
    assert(stepper_start(STEP_UP, 1U));
    assert(!stepper_start(STEP_DOWN, 8U));
    TIM2_IRQHandler();
    assert(stepper_snapshot().remaining == 1U && irq_mask == 1U);
    irq_mask = 0U;
    fire_tick();
    assert(motion.phase == 7U && motion.remaining == 0U);
    assert(port_a.BSRR == 0x8000U && port_b.BSRR == 0x180020U);
    fire_tick();
    assert(motion.state == STEP_DONE && !(timer.CR1 & TIM_CR1_CEN));
    assert(stepper_start(STEP_DOWN, 3U));
    fire_tick();
    assert(motion.phase == 0U && motion.remaining == 2U);
    /* Ngay cả khi PA11 đổi mức, lệnh vẫn chạy đúng số bước. */
    port_a.IDR = GPIO_IDR_IDR11;
    fire_tick();
    fire_tick();
    fire_tick();
    assert(motion.state == STEP_DONE && !motion.remaining && motion.phase == 2U);
    assert(stepper_start(STEP_UP, 4U));
    stepper_stop();
    fire_tick();
    assert(motion.state == STEP_STOPPED && motion.remaining == 4U);
    assert(irq_mask == 0U && port_a.BSRR == H4_PA_RESET && port_b.BSRR == H4_PB_RESET);
    puts("PASS: TIM2 stopped, clock/period limits, 24 H4 permutations x 8 phases");
    return 0;
}

