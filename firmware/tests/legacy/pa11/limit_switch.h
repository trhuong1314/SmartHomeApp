/** @file limit_switch.h
 * @brief Công tắc hành trình dưới của rèm, CN3, tích cực mức cao.
 */
#ifndef DRIVERS_LIMIT_SWITCH_H
#define DRIVERS_LIMIT_SWITCH_H

#include <stdbool.h>

/** @brief Bật GPIOA, cấu hình PA11 input floating với R12 kéo xuống ngoài. */
void limit_switch_init(void);

/** @brief Đọc trực tiếp IDR sau limit_switch_init(), không chờ chống dội.
 * @return true khi PA11 cao. Mức thấp không cho biết rèm đã mở hết.
 * @pre Khởi tạo GPIO trước khi bật bất kỳ ngắt phát bước nào.
 */
bool limit_switch_read_raw(void);

#endif
