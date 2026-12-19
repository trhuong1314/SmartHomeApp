/*
 * alarm_io.c
 *
 *  Created on: 8 thg 12, 2026
 *      Author: truong
 */

#include "alarm_io.h"
#include "stm32f103xb.h"

#define ALARM_PORT		GPIOB
#define BUZZER_PIN		13U
#define FAN_PIN			14U /* SỬA: quạt hút tại CN2, PB15 để chưa dùng. */

void alarm_io_init (void)
{
	// Bật clock cho GPIOB
	RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
	(void)RCC->APB2ENR;

	/* Nạp mức nghỉ trước khi bật output. Giả định hai tải kích mức cao. */
	alarm_io_all_off();
	// Cấu hình chân còi PB13
	uint32_t crh = ALARM_PORT->CRH;
	crh &= ~(GPIO_CRH_MODE13 | GPIO_CRH_CNF13);
	crh |= GPIO_CRH_MODE13_1;						// MODE=10 (output 2MHz), CNF=00 (push-pull)

	// cấu hình chân quạt PB14
	crh &= ~(GPIO_CRH_MODE14 | GPIO_CRH_CNF14);
	crh |= GPIO_CRH_MODE14_1;

	ALARM_PORT->CRH = crh;

}

void alarm_io_set_buzzer (bool on)
{
	if (on) {
		ALARM_PORT->BSRR = (1U << BUZZER_PIN);		// kích mức cao
	} else {
		ALARM_PORT->BRR = (1U << BUZZER_PIN);		// kéo xuống thấp
	}
}

void alarm_io_set_fan (bool on)
{
	if (on) {
			ALARM_PORT->BSRR = (1U << FAN_PIN);		// kích mức cao
	} else {
			ALARM_PORT->BRR = (1U << FAN_PIN);		// kéo xuống thấp
	}
}
void alarm_io_all_off (void)
{
	ALARM_PORT->BRR = (1U << BUZZER_PIN) | (1U << FAN_PIN);
}
