/* Điều khiển một SG90: PB8 / TIM4_CH3, dùng chung hai bản ứng dụng. */
#include "servo.h"
#include "stm32f103xb.h"
#include <stdbool.h> /* C99: bool, true và false. */
#include <stddef.h>

#define SERVO_PORT           GPIOB
#define SERVO_COUNTER_HZ     1000000UL
#define SERVO_TIM4_MAX_HZ    72000000UL /* Giới hạn timer trên STM32F103C8. */

static servo_config_t active_cfg;
static bool servo_initialized = false;

static servo_status_t compute_timebase(const servo_config_t *cfg,
                                       uint16_t *psc,
                                       uint16_t *arr)
{
    /* Hai kết quả phải có vùng nhớ riêng. Không ghi gì trước khi kiểm tra xong. */
    if (cfg == NULL || psc == NULL || arr == NULL || psc == arr) {
        return SERVO_INVALID_ARG;
    }

    /* Phép chia phải chính xác để mỗi tick thật sự tương ứng 1 µs. */
    if (cfg->timer_hz < SERVO_COUNTER_HZ || cfg->timer_hz > SERVO_TIM4_MAX_HZ ||
        cfg->timer_hz % SERVO_COUNTER_HZ != 0U) {
        return SERVO_INVALID_CLOCK;
    }
    if (cfg->min_us == 0U || cfg->min_us >= cfg->max_us ||
        cfg->max_us >= cfg->period_us) {
        return SERVO_INVALID_ARG;
    }

    /* PSC tối đa 71. ARR = 65535 vẫn cho phép chu kỳ 65536 tick. */
    const uint32_t psc_calc = cfg->timer_hz / SERVO_COUNTER_HZ - 1U;
    const uint32_t arr_calc = cfg->period_us - 1U;
    if (arr_calc > UINT16_MAX) {
        return SERVO_INVALID_ARG;
    }

    *psc = (uint16_t)psc_calc;
    *arr = (uint16_t)arr_calc;
    return SERVO_OK;
}

servo_status_t servo_init_config(const servo_config_t *cfg)
{
    uint16_t psc = 0U;
    uint16_t arr = 0U;

    servo_status_t st = compute_timebase(cfg, &psc, &arr);
    if (st != SERVO_OK) {
        return st;
    }

    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;
    (void)RCC->APB2ENR;
    (void)RCC->APB1ENR;

    RCC->APB1RSTR |= RCC_APB1RSTR_TIM4RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_TIM4RST;

    /* TIM4 dùng riêng cho servo. Chuẩn bị kênh trước khi nối ra PB8. */
    TIM4->PSC = psc;
    TIM4->ARR = arr;
    /* CH3, PWM mode 1, OC3PE nạp lệnh ở biên chu kỳ. */
    TIM4->CCMR2 = TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3PE;
    /* Khởi động không phát xung cho tới khi nhận lệnh hợp lệ */
    TIM4->CCR3 = 0U;
    TIM4->CR1 = TIM_CR1_ARPE;
    /* UG nạp PSC và các giá trị chờ trước khi chạy, sau đó dọn cờ. */
    TIM4->EGR = TIM_EGR_UG;
    TIM4->SR = 0U;
    TIM4->CCER = TIM_CCER_CC3E;
    TIM4->CR1 |= TIM_CR1_CEN;

    /* PB8 AF push-pull 2 MHz, giữ PB12–14. TIM4 không cần MOE. */
    uint32_t crh = SERVO_PORT->CRH;
    crh &= ~(GPIO_CRH_MODE8 | GPIO_CRH_CNF8);
    SERVO_PORT->CRH = crh | GPIO_CRH_MODE8_1 | GPIO_CRH_CNF8_1;

    active_cfg = *cfg;
    servo_initialized = true;
    return SERVO_OK;
}

servo_status_t servo_set_pulse_us(int32_t pulse_us)
{
    if (!servo_initialized) {
        return SERVO_NOT_INITIALIZED;
    }
    if (pulse_us < 0) {
        return SERVO_INVALID_ARG;
    }
    uint32_t pulse = (uint32_t)pulse_us;
    if (pulse < active_cfg.min_us || pulse > active_cfg.max_us) {
        return SERVO_INVALID_ARG;
    }
    /* Không phát UG giữa chu kỳ vì sẽ khởi động lại bộ đếm. */
    TIM4->CCR3 = pulse;
    return SERVO_OK;
}
