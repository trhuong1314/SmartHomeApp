/*
 * alarm_io.h
 *
 *  Created on: 8 thg 12, 2026
 *      Author: truong
 */

#ifndef MODULES_ALARM_IO_H_
#define MODULES_ALARM_IO_H_

#include <stdbool.h>

/// @brief Khởi tạo PB13 và PB14 thành output Push-Pull, mức thấp ban đầu
void alarm_io_init (void);

/// @brief Bật/tắt còi (buzzer), true = bật (mức cao)
void alarm_io_set_buzzer (bool on);

/// @brief Bật/tắt quạt hút, true = bật (mức cao)
void alarm_io_set_fan (bool on);

/// @brief Tắt cả còi và quạt khi khởi tạo. Mất ADC không tự xóa yêu cầu báo
void alarm_io_all_off (void);

#endif /* MODULES_ALARM_IO_H_ */
