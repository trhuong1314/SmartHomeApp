/** @file timebase_us.h
 * @brief Đo khoảng thời gian ngắn bằng DWT Cycle Counter (Cortex-M3).
 *
 * Quy ước:
 *  - Lưu mốc thô (cycles) rồi trừ unsigned trước khi chia để tránh sai số
 *    khi bộ đếm 32-bit quay vòng.
 *  - Khoảng đo phải ngắn hơn một vòng đếm (2^32 chu kỳ, ~536.87 s tại 8 MHz)
 *    và clock lõi không đổi trong suốt phép đo.
 *  - Không dùng cho thời gian ngủ (sleep) hoặc khi dừng ở breakpoint.
 */
#ifndef MODULES_TIMEBASE_US_H_
#define MODULES_TIMEBASE_US_H_

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Khởi tạo và kiểm tra bộ đếm chu kỳ DWT.
 * @param core_clock_hz Tần số lõi CPU (Hz), phải khác 0 và chia hết cho 1 MHz.
 * @return true nếu DWT hoạt động và đếm tiến triển; false nếu clock không hỗ
 *         trợ hoặc phần cứng không có bộ đếm hợp lệ.
 * @note Gọi một lần khi khởi động hệ thống. Giữ nguyên mốc CYCCNT đang chạy.
 */
bool timebase_us_init(uint32_t core_clock_hz);

/**
 * @brief Đọc giá trị chu kỳ thô hiện tại từ DWT->CYCCNT.
 * @return Số chu kỳ lõi (32-bit, có thể quay vòng).
 * @note Chỉ gọi sau khi timebase_us_init() trả true.
 */
uint32_t timebase_cycles_now(void);

/**
 * @brief Tính hiệu số chu kỳ giữa hai mốc thô (hàm thuần, test được trên PC).
 * @param start Mốc chu kỳ bắt đầu.
 * @param end   Mốc chu kỳ kết thúc.
 * @return (uint32_t)(end - start), xử lý đúng quay vòng 32-bit.
 */
uint32_t timebase_cycles_elapsed(uint32_t start, uint32_t end);

/**
 * @brief Đổi hiệu chu kỳ thô sang micro-giây.
 * @param start_cycles Mốc chu kỳ bắt đầu.
 * @param end_cycles   Mốc chu kỳ kết thúc.
 * @return Số micro-giây (chia nguyên, làm tròn xuống).
 * @note Cần gọi timebase_us_init() thành công trước. Nếu chưa init, trả 0.
 * Giá trị 0 cũng có thể là khoảng dưới 1 µs, không dùng để kiểm tra init.
 */
uint32_t timebase_us_elapsed(uint32_t start_cycles, uint32_t end_cycles);

#endif /* MODULES_TIMEBASE_US_H_ */
