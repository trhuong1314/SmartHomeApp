/** @file adc.c
 * @brief Driver ADC đọc MQ-2 trên PB1 (kênh IN9), polling không chặn
 *
 * Máy trạng thái: OFF -> POWER_WAIT -> RESET_CAL_WAIT -> CAL_WAIT -> READY -> CONVERTING -> READY
 * 				(timeout bất kỳ) -> FAULT
 *
 * Nguyên tắc:
 * 	- Không vòng lặp chờ, không delay, không dùng timebase/FreeRTOS
 * 	- Caller truyền now_ms; driver dùng phép trừ để so sánh mốc
 * 	- Một caller sở hữu, không gọi đồng thời từ nhiều task/ISR
 */
#include "adc.h"
#include "stm32f103xb.h"


#define ADC_GPIO_PORT			GPIOB
#define ADC_GPIO_CLOCK_ENABLE	RCC_APB2ENR_IOPBEN
#define	ADC_CHANNEL				9U

#define ADC_PCLK2_HZ			8000000UL

#define ADC_POWER_STABLE_MS		2U					// chờ nguồn ổn định sau ADON
#define ADC_CAL_TIMEOUT_MS		10U					// mỗi bước RSTCAL/CAL tối đa
#define ADC_CONV_TIMEOUT_MS		5U					// deadline phần mềm cho phép đo

#define ADC_GPIO_CRL_MASK		(GPIO_CRL_MODE1 | GPIO_CRL_CNF1)
// Analog input: MODE=00, CNF=00 -> chỉ cần xóa mask là đủ
#define ADC_GPIO_CRL_ANALOG		0U
#define ADC_RAW_MASK                0x0FFFU /* Kết quả ADC 12 bit, căn phải. */

// Sample time 239.5 cycles cho kênh 9 (SMP9 = 0b111 trong SMPR2)
#define ADC_SMP9_239_5			(ADC_SMPR2_SMP9_2 | ADC_SMPR2_SMP9_1 | ADC_SMPR2_SMP9_0)

typedef enum {
	ADC_STATE_OFF = 0U,				// chưa bật, chờ init_start
	ADC_STATE_POWER_WAIT,			// đã ADON, chờ 2ms nguồn ổn định
	ADC_STATE_RESET_CAL_WAIT,		// đã đặt RSTCAL, chờ bit tự xóa
	ADC_STATE_CAL_WAIT,			// đã đặt CAL, chờ bit tự xóa
	ADC_STATE_READY,				// sẵn sàng nhận adc_start
	ADC_STATE_CONVERTING,			// đã SWSTART, chờ EOC hoặc timeout
	ADC_STATE_FAULT					// lỗi đã chốt, chờ init_start để phục hồi
}adc_state_t;

static adc_state_t adc_state = ADC_STATE_OFF;
static uint32_t adc_step_start_ms = 0U;			// Mốc của bước hiện tại

// hàm nội bộ: chuyển sang FAULT và tắt ADON
static void adc_enter_fault(void) {
	ADC1->CR2 &= ~ADC_CR2_ADON;
	adc_state = ADC_STATE_FAULT;
}

adc_status_t adc_init_start(uint32_t pclk2_hz, uint32_t now_ms)
{
	// Kiểm tra clock/trạng thái trước tác động phần cứng
	/* SỬA: từ khóa C là return, không phải RETURN. */
	if (pclk2_hz != ADC_PCLK2_HZ) return ADC_INVALID_ARG;

	// Đang khởi tạo hoặc đang đo thì trả về BUSY, không reset ngoại vi
	if (adc_state == ADC_STATE_POWER_WAIT ||
		adc_state == ADC_STATE_RESET_CAL_WAIT ||
		adc_state == ADC_STATE_CAL_WAIT ||
		adc_state == ADC_STATE_CONVERTING) return ADC_BUSY;

	// Chỉ nhận từ OFF hoặc READY, FAULT
	// bật GPIOB/ADC1
	RCC->APB2ENR |= ADC_GPIO_CLOCK_ENABLE | RCC_APB2ENR_ADC1EN;
	(void)RCC->APB2ENR;

	// Reset riêng ADC1 qua APB2RSTR: đặt bit rồi xóa để tạo xung reset
	RCC->APB2RSTR |= RCC_APB2RSTR_ADC1RST;
	RCC->APB2RSTR &= ~ RCC_APB2RSTR_ADC1RST;

	// Đặt ADCPRE/2
	uint32_t config = RCC->CFGR;
	config &= ~RCC_CFGR_ADCPRE;		// Xóa cấu hình cũ
	config |= RCC_CFGR_ADCPRE_DIV2;
	RCC->CFGR = config;

	/* Retry có thể trùng ISR TIM3 đổi PB0. Chỉ bảo vệ đọc-sửa-ghi CRL. */
	const uint32_t primask = __get_PRIMASK();
	__disable_irq();
	uint32_t crl = ADC_GPIO_PORT->CRL;
	crl &= ~ADC_GPIO_CRL_MASK;
	crl |= ADC_GPIO_CRL_ANALOG;
	ADC_GPIO_PORT->CRL = crl;
	__set_PRIMASK(primask);

	// Cấu hình adc1: SINGLE REGULAR, căn phải, một kênh IN9, không scan/continuous/DMA/IRQ
	ADC1->CR1 = 0;                            			/* SCAN=0, không ngắt */
	ADC1->CR2 = 0;                            			/* CONT=0, ALIGN=0, DMA=0, EXTSEL=0 */
	ADC1->SMPR2 = ADC_SMP9_239_5;             			/* sample time kênh 9 */
	ADC1->SQR1 = 0;                           			/* L=0 → 1 conversion */
	ADC1->SQR3 = (ADC_CHANNEL << ADC_SQR3_SQ1_Pos); 	/* SQ1 = kênh 9 */

	//Trigger phần mềm: EXTSEL = SWSTART (0b111), EXTTRIG = 1
	ADC1->CR2 |= ADC_CR2_EXTSEL;
	ADC1->CR2 |= ADC_CR2_EXTTRIG;

	// Bật ADON, vào POWER_WAIT, lưu mốc
	ADC1->CR2 |= ADC_CR2_ADON;
	adc_state = ADC_STATE_POWER_WAIT;
	adc_step_start_ms = now_ms;
	return ADC_BUSY;
}

adc_status_t adc_init_poll(uint32_t now_ms)
{
	switch (adc_state){
	case ADC_STATE_POWER_WAIT:
		// chờ đủ 2ms rồi đặt RSTCAL
		if ((uint32_t)(now_ms - adc_step_start_ms) >= ADC_POWER_STABLE_MS) {
			ADC1->CR2 |= ADC_CR2_RSTCAL;
			adc_state = ADC_STATE_RESET_CAL_WAIT;
			adc_step_start_ms = now_ms;
		}
		/* SỬA: dùng đúng mã ADC_BUSY đã khai báo trong adc.h. */
		return ADC_BUSY;

	case ADC_STATE_RESET_CAL_WAIT:
		/* SỬA: xét hạn trước cờ hoàn tất. Caller đến muộn >=10 ms
		 * vẫn báo TIMEOUT dù RSTCAL đã xóa; không khởi động CAL tiếp. */
		if ((uint32_t)(now_ms - adc_step_start_ms) >= ADC_CAL_TIMEOUT_MS) {
			adc_enter_fault();
			return ADC_TIMEOUT;
		}
		if ((ADC1->CR2 & ADC_CR2_RSTCAL) == 0) {
			ADC1->CR2 |= ADC_CR2_CAL;
			adc_state = ADC_STATE_CAL_WAIT;
			adc_step_start_ms = now_ms;
			return ADC_BUSY;
		}

		return ADC_BUSY;

	case ADC_STATE_CAL_WAIT:
		/* SỬA: cùng quy tắc deadline với RSTCAL và adc_try_read.
		 * Trước đây CAL=0 được chấp nhận ngay cả khi đã hết hạn. */
		if ((uint32_t)(now_ms - adc_step_start_ms) >= ADC_CAL_TIMEOUT_MS) {
			adc_enter_fault();
			return ADC_TIMEOUT;
		}
		if ((ADC1->CR2 & ADC_CR2_CAL) == 0U) {
			adc_state = ADC_STATE_READY;
			return ADC_OK;
		}

		return ADC_BUSY;

	case ADC_STATE_READY:
		return ADC_OK;

	case ADC_STATE_FAULT:
		return ADC_TIMEOUT;		// lỗi đã chốt, chờ init_start
	default:
		return ADC_NOT_READY;
	}
}

adc_status_t adc_start(uint32_t now_ms)
{
	if (adc_state != ADC_STATE_READY) {
		if (adc_state == ADC_STATE_CONVERTING ||
			adc_state == ADC_STATE_POWER_WAIT ||
			adc_state == ADC_STATE_CAL_WAIT ||
			adc_state == ADC_STATE_RESET_CAL_WAIT) {
			return ADC_BUSY;
		}
		return ADC_NOT_READY;
	}

	/* Đọc DR bỏ dữ liệu cũ và xóa EOC; đọc SR không xóa STRT.
	 * Driver hiện không dùng STRT để quyết định phép đo hoàn tất. */
	(void)ADC1->DR;

	// Kích hoạt SWSTART, lưu mốc, chuyển CONVERTING
	ADC1->CR2 |= ADC_CR2_SWSTART;
	adc_state = ADC_STATE_CONVERTING;
	adc_step_start_ms = now_ms;
	return ADC_OK;
}

adc_status_t adc_try_read(uint32_t now_ms, uint16_t *out_raw)
{
	// Nếu NULL thì trả lỗi, không đổi trạng thái
	if (out_raw == 0) {
		return ADC_INVALID_ARG;
	}

	switch (adc_state)
	{
	case ADC_STATE_CONVERTING:
		// Kiểm tra deadline 5ms trước khi xét EOC
		// Caller đến muộn -> bỏ mẫu dù phần cứng có thể đã xong
		if ((uint32_t)(now_ms - adc_step_start_ms) >= ADC_CONV_TIMEOUT_MS) {
			adc_enter_fault();
			return ADC_TIMEOUT;
		}

		//Trong hạn: chưa có EOC -> BUSY
		if ((ADC1->SR & ADC_SR_EOC) == 0U) {
			return ADC_BUSY;
		}

		// Có EOC đọc DR 1 lần, ghi output, về READY
		uint16_t raw = (uint16_t)(ADC1->DR & ADC_RAW_MASK);		// 12 bit thấp
		*out_raw = raw;
		adc_state = ADC_STATE_READY;
		return ADC_OK;

	case ADC_STATE_OFF:
	case ADC_STATE_POWER_WAIT:
	case ADC_STATE_RESET_CAL_WAIT:
	case ADC_STATE_CAL_WAIT:
	case ADC_STATE_READY:
	     return ADC_NOT_READY;

	case ADC_STATE_FAULT:
	default:
		return ADC_TIMEOUT;
	}
}
