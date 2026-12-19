/** @file clock_ms.h
 * @brief Giao diện thời gian dùng chung. Mỗi ứng dụng cung cấp một định nghĩa.
 */
#ifndef CLOCK_MS_H
#define CLOCK_MS_H

#include <stdint.h>

/** @brief Đọc mốc ms tăng theo thời gian, quay vòng theo uint32_t.
 * @note Gọi sau khi nguồn tick hoạt động. Tính khoảng thời gian bằng phép trừ unsigned.
 */
uint32_t timebase_now_ms(void);

#endif
