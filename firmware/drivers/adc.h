#ifndef DRIVERS_ADC_H_
#define DRIVERS_ADC_H_

#include <stdint.h>

typedef enum {
    ADC_OK = 0,
    ADC_BUSY,
    ADC_NOT_READY,
    ADC_INVALID_ARG,
    ADC_TIMEOUT
} adc_status_t;

/** @brief Bắt đầu khởi tạo ADC1/PB1, không chờ hiệu chuẩn.
 * @param pclk2_hz Clock APB2 thực tế; bài này chỉ hỗ trợ 8000000 Hz.
 * @param now_ms Giờ mili giây từ ứng dụng.
 * @return BUSY khi đã bắt đầu/đang bận; INVALID_ARG nếu clock không hỗ trợ.
 * @note Chỉ khởi tạo lại từ OFF, READY hoặc FAULT; không ngắt phép đo đang chạy.
 */
adc_status_t adc_init_start(uint32_t pclk2_hz, uint32_t now_ms);

/** @brief Tiến thêm một bước khởi tạo, không dùng vòng chờ.
 * @param now_ms Giờ mili giây hiện tại.
 * @return OK khi READY; BUSY khi đang khởi tạo; TIMEOUT khi lỗi đã chốt;
 * NOT_READY nếu OFF hoặc đang đo.
 */
adc_status_t adc_init_poll(uint32_t now_ms);

/** @brief Bắt đầu một phép đo regular channel 9.
 * @param now_ms Mốc bắt đầu để tính timeout.
 * @return OK khi nhận yêu cầu; BUSY nếu đang khởi tạo/đo;
 * NOT_READY nếu OFF/FAULT.
 */
adc_status_t adc_start(uint32_t now_ms);

/** @brief Thử lấy một kết quả; không chờ EOC.
 * @param now_ms Giờ hiện tại, cùng nguồn với adc_start.
 * @param out_raw Nhận 0..4095 chỉ khi trả OK; giữ nguyên khi lỗi/BUSY.
 * @return OK, BUSY, INVALID_ARG (NULL), TIMEOUT hoặc NOT_READY.
 * @note Một main/task sở hữu ADC; không gọi đồng thời từ task khác/ISR.
 */
adc_status_t adc_try_read(uint32_t now_ms, uint16_t *out_raw);

#endif
