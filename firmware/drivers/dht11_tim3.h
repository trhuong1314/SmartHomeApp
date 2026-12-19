#ifndef DRIVERS_DHT11_TIM3_H_
#define DRIVERS_DHT11_TIM3_H_

#include "dht11_decode.h"

/** @brief Chuẩn bị TIM3 ở 1 MHz, CH3 bắt cạnh xuống trên PB0.
 * @param timer_clock_hz Clock đầu vào TIM3 trước PSC, đơn vị Hz.
 * @return BUSY khi đang đo, INVALID_ARG khi clock sai, OK khi cấu hình xong.
 * @note Dành riêng TIM3, PB0 open-drain có kéo lên ngoài. Không dùng đồng thời với polling.
 */
dht11_status_t dht11_tim3_init(uint32_t timer_clock_hz);

/** @brief B3: kéo thấp PB0 và hẹn CC1 sau 19 ms, không chờ trong hàm.
 * @return NOT_READY khi chưa sẵn sàng, BUSY nếu đang đo, OK khi đã hẹn.
 * TIMEOUT nếu lỡ mốc trong khi lập lịch.
 * @note Chỉ gọi từ một task hoặc vòng chính. Cần cho phép ngắt TIM3 khi chạy.
 */
dht11_status_t dht11_tim3_start(void);

/** @brief Hủy nếu còn đang đo, nhả PB0. Không xóa khung đã hoàn tất.
 * @note Gọi từ chủ sở hữu khi hết hạn dự phòng, sau đó gọi try_read. */
void dht11_tim3_abort_if_busy(void);

/** @brief B4.3: thử lấy mẫu nhiệt độ/độ ẩm từ khung đã thu.
 * @param temp_c       Nơi nhận nhiệt độ (°C); chỉ ghi khi trả DHT11_OK.
 * @param humidity_pct Nơi nhận độ ẩm (%RH); chỉ ghi khi trả DHT11_OK.
 * @return DHT11_OK khi giải mã thành công; DHT11_BUSY nếu đang thu;
 *         DHT11_NOT_READY nếu chưa có khung; các mã lỗi khác khi khung
 *         bị timeout, overcapture hoặc giải mã/checksum thất bại.
 * @note Gọi từ vòng chính hoặc task sở hữu. Hai đầu ra khác địa chỉ. Không gọi trong ISR.
 */
dht11_status_t dht11_tim3_try_read(uint8_t *temp_c, uint8_t *humidity_pct);

#endif
