/** @file stepper_tim.c
 * @brief Phát nửa bước hữu hạn bằng TIM2.
 */
#include "stepper_tim.h"
#include "stepper_phase.h"
#include "stm32f103xb.h"

static volatile step_snapshot_t motion;
static stepper_phase_t phases[STEPPER_PHASE_COUNT];
static bool timer_ready;
static bool down_forward;

/* Theo số chân H4: 1 = PB5, 2 = PB4, 3 = PB3, 4 = PA15. */
#define H4_CLOCKS (RCC_APB2ENR_AFIOEN | RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN)
#define H4_PB_RESET (GPIO_BSRR_BR5 | GPIO_BSRR_BR4 | GPIO_BSRR_BR3)
#define H4_PA_RESET GPIO_BSRR_BR15
#define H4_PB_MASK (GPIO_CRL_MODE5 | GPIO_CRL_CNF5 | \
                    GPIO_CRL_MODE4 | GPIO_CRL_CNF4 | \
                    GPIO_CRL_MODE3 | GPIO_CRL_CNF3)
#define H4_PA_MASK (GPIO_CRH_MODE15 | GPIO_CRH_CNF15)
#define H4_PB_OUTPUT (GPIO_CRL_MODE5_1 | GPIO_CRL_MODE4_1 | GPIO_CRL_MODE3_1)
#define H4_PA_OUTPUT GPIO_CRH_MODE15_1

void stepper_gpio_init(void)
{
    RCC->APB2ENR |= H4_CLOCKS;
    (void)RCC->APB2ENR;

    /* Nạp mức 0 trước khi chân trở thành đầu ra. BSRR chỉ ghi lệnh. */
    GPIOB->BSRR = H4_PB_RESET;
    GPIOA->BSRR = H4_PA_RESET;

    /* SWJ_CFG chỉ ghi. Bỏ toàn bộ giá trị đọc lại của trường này.
     * 010 giải phóng PA15, PB3, PB4 nhưng giữ SWD trên PA13, PA14. */
    const uint32_t remap = AFIO->MAPR & ~AFIO_MAPR_SWJ_CFG;
    AFIO->MAPR = remap | AFIO_MAPR_SWJ_CFG_JTAGDISABLE;

    /* CNF = 00, MODE = 10: push-pull 2 MHz. Giữ nguyên các chân khác. */
    GPIOB->CRL = (GPIOB->CRL & ~H4_PB_MASK) | H4_PB_OUTPUT;
    GPIOA->CRH = (GPIOA->CRH & ~H4_PA_MASK) | H4_PA_OUTPUT;
}

#define STEPPER_TICK_HZ 1000000U
#define STEPPER_IRQ_PRIORITY 7U

bool stepper_tim_init(uint32_t timer_hz, uint32_t period_us)
{
    /* ARR = 0 chặn bộ đếm. Kiểm tra trước khi trừ 1 và ghi thanh ghi. */
    if (timer_hz < STEPPER_TICK_HZ || timer_hz % STEPPER_TICK_HZ != 0U ||
        period_us < 2U || period_us > UINT16_MAX + 1U) {
        return false;
    }

    NVIC_DisableIRQ(TIM2_IRQn);
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;
    TIM2->DIER = 0U;
    TIM2->CR1 = TIM_CR1_URS; /* CEN = 0, chỉ tràn đếm mới yêu cầu ngắt. */
    TIM2->SMCR = 0U;         /* Clock nội, độc lập với tín hiệu ngoài. */
    TIM2->PSC = timer_hz / STEPPER_TICK_HZ - 1U;
    TIM2->ARR = period_us - 1U;
    TIM2->EGR = TIM_EGR_UG;  /* Nạp PSC và đưa bộ đếm về đầu chu kỳ. */
    TIM2->SR = 0U;           /* Xóa mọi cờ lúc khởi tạo TIM2 dùng riêng. */
    NVIC_ClearPendingIRQ(TIM2_IRQn);
    NVIC_SetPriority(TIM2_IRQn, STEPPER_IRQ_PRIORITY);
    timer_ready = true;
    return true;
}


bool stepper_configure(const uint8_t pins[4], bool forward_is_down)
{
    if (!timer_ready || motion.state != STEP_DISABLED ||
        !stepper_build_phases(pins, phases)) {
        return false;
    }
    down_forward = forward_is_down;
    motion.state = STEP_IDLE;
    return true;
}

static void write_phase(uint8_t index)
{
    const stepper_phase_t p = phases[index];
    GPIOB->BSRR = p.port_b;
    GPIOA->BSRR = p.port_a;
}

/* Chỉ gọi trong ngắt TIM2 hoặc trong vùng khóa ngắt. */
static void finish(step_state_t reason)
{
    TIM2->DIER = 0U;
    TIM2->CR1 &= ~TIM_CR1_CEN;
    TIM2->SR = 0U;
    NVIC_ClearPendingIRQ(TIM2_IRQn);
    GPIOB->BSRR = H4_PB_RESET;
    GPIOA->BSRR = H4_PA_RESET;
    motion.state = reason;
}

bool stepper_start(step_direction_t direction, uint32_t steps)
{
    if (!steps || (direction != STEP_UP && direction != STEP_DOWN)) {
        return false;
    }
    const uint32_t key = __get_PRIMASK();
    __disable_irq();
    bool allowed = motion.state != STEP_DISABLED && motion.state != STEP_RUNNING;
    if (allowed) {
        motion.direction = direction;
        motion.remaining = steps;
        motion.state = STEP_RUNNING;
        /* Cấp lại pha gần nhất một chu kỳ trước bước đầu tiên. */
        write_phase(motion.phase);
        TIM2->EGR = TIM_EGR_UG;
        TIM2->SR = 0U;
        NVIC_ClearPendingIRQ(TIM2_IRQn);
        NVIC_EnableIRQ(TIM2_IRQn);
        TIM2->DIER = TIM_DIER_UIE;
        TIM2->CR1 |= TIM_CR1_CEN;
    }
    __set_PRIMASK(key);
    return allowed;
}

void stepper_stop(void)
{
    const uint32_t key = __get_PRIMASK();
    __disable_irq();
    if (motion.state == STEP_RUNNING) {
        finish(STEP_STOPPED);
    }
    __set_PRIMASK(key);
}

step_snapshot_t stepper_snapshot(void)
{
    const uint32_t key = __get_PRIMASK();
    __disable_irq();
    const step_snapshot_t copy = motion;
    __set_PRIMASK(key);
    return copy;
}

void TIM2_IRQHandler(void)
{
    if (!(TIM2->DIER & TIM_DIER_UIE) || !(TIM2->SR & TIM_SR_UIF)) {
        return;
    }
    TIM2->SR = 0U; /* TIM2 chỉ dùng sự kiện cập nhật. */
    if (motion.state != STEP_RUNNING) {
        return;
    }
    if (!motion.remaining) {
        /* Giữ pha cuối đủ một chu kỳ trước khi nhả dòng. */
        finish(STEP_DONE);
    } else {
        const bool forward = (motion.direction == STEP_DOWN) == down_forward;
        const unsigned delta = forward ? 1U : STEPPER_PHASE_COUNT - 1U;
        motion.phase = (motion.phase + delta) % STEPPER_PHASE_COUNT;
        write_phase(motion.phase);
        --motion.remaining;
    }
}
