/*
 * limit_switch.c
 *
 *  Created on: 30 thg 11, 2026
 *      Author: truong
 */

/*
 * @brief Cấu hình PA11 input floating và đọc mức thô
 */

#include "limit_switch.h"
#include "stm32f103xb.h"

// Theo schematic CN3.2 nối PA11, R12 1k kéo xuống GND
// Tiếp điểm dưới thường hở. Chạm đáy nối CN3.1 (3V3) với CN3.2.
#define LIMIT_GPIO_PORT             GPIOA
#define LIMIT_GPIO_PIN              11U
#define LIMIT_GPIO_CLOCK_ENABLE     RCC_APB2ENR_IOPAEN
#define LIMIT_GPIO_CONFIG_MASK      (GPIO_CRH_MODE11 | GPIO_CRH_CNF11)
#define LIMIT_GPIO_CONFIG           (GPIO_CRH_CNF11_0)

void limit_switch_init(void)
{
    RCC->APB2ENR |= LIMIT_GPIO_CLOCK_ENABLE;
    (void)RCC->APB2ENR;

    uint32_t config = LIMIT_GPIO_PORT->CRH;
    config &= ~LIMIT_GPIO_CONFIG_MASK;
    config |= LIMIT_GPIO_CONFIG;
    LIMIT_GPIO_PORT->CRH = config;
}

bool limit_switch_read_raw(void)
{
    /* IDR11: 1 = mức cao = tiếp điểm đóng (theo mạch active-high). */
    return ((LIMIT_GPIO_PORT->IDR & (1UL << LIMIT_GPIO_PIN)) != 0UL);
}
