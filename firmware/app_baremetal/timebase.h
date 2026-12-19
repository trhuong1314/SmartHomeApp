/*
 * timebase.h
 *
 *  Created on: 10 thg 11, 2026
 *      Author: truong
 */

#ifndef APP_BAREMETAL_TIMEBASE_H_
#define APP_BAREMETAL_TIMEBASE_H_

#include <stdbool.h>
#include "clock_ms.h"

/**
 * @brief Khởi tạo mốc thời gian 1ms
 * @param core_clock_hz tần số HCLK hiện tại, đơn vị Hz
 * @return true nếu cấu hình hợp lệ, ngược lại false (không đổi cấu hình cũ)
 * @note core_clock_hz phải chia hết cho 1000 và cho LOAD trong [1, 0xFFFFFF]
 * @note Gọi một lần khi khởi động, trước các tác vụ dùng thời gian
 * @note Chỉ dành cho non-RTOS; bản RTOS để kernel quản lý SysTick
 */
bool timebase_init(uint32_t core_clock_hz);

#endif /* APP_BAREMETAL_TIMEBASE_H_ */
