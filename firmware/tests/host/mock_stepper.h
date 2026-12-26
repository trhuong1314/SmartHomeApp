/* Thanh ghi RAM giả lưu giá trị ghi, không mô phỏng mức điện tại chân. */
#include <assert.h>
#include <stdio.h>
#include "stm32f103xb.h"
#include "stepper_phase.h"

static TIM_TypeDef timer;
static unsigned disabled, cleared, priority;
#undef TIM2
#define TIM2 (&timer)
#undef NVIC_DisableIRQ
#undef NVIC_ClearPendingIRQ
#undef NVIC_SetPriority
#define NVIC_DisableIRQ(n) do { assert((n) == TIM2_IRQn); disabled++; } while (0)
#define NVIC_ClearPendingIRQ(n) do { assert((n) == TIM2_IRQn); cleared++; } while (0)
#define NVIC_SetPriority(n,p) do { assert((n) == TIM2_IRQn); priority = (p); } while (0)

static RCC_TypeDef clocks;
static AFIO_TypeDef remaps;
static GPIO_TypeDef port_a, port_b;
#undef RCC
#undef AFIO
#undef GPIOA
#undef GPIOB
#define RCC (&clocks)
#define AFIO (&remaps)
#define GPIOA (&port_a)
#define GPIOB (&port_b)
#undef NVIC_EnableIRQ
#define NVIC_EnableIRQ(n) assert((n) == TIM2_IRQn)
static uint32_t irq_mask;
#define __get_PRIMASK() irq_mask
#define __disable_irq() (irq_mask = 1U)
#define __set_PRIMASK(key) (irq_mask = (key))
#include "../../drivers/stepper_tim.c"

static void fire_tick(void)
{
    timer.SR = TIM_SR_UIF;
    TIM2_IRQHandler();
}



