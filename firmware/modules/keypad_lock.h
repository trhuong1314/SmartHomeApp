/*
 * keypad_lock.h
 *
 *  Created on: 9 thg 12, 2026
 *      Author: truong
 */

#ifndef MODULES_KEYPAD_LOCK_H_
#define MODULES_KEYPAD_LOCK_H_

#include <stdbool.h>
#include <stdint.h>
#include "keypad.h"

typedef enum {
    LOCK_STATE_LOCKED = 0,
    LOCK_STATE_UNLOCKED,
    LOCK_STATE_FAULT /* Lệnh servo bị từ chối hoặc chưa khởi tạo. */
} lock_state_t;

/**
 * @brief Khởi tạo module khóa, ra lệnh khóa sau servo_init_config().
 * @param now_ms Mốc thời gian hiện tại (ms).
 * @return FAULT nếu không gửi được lệnh khóa. Khởi tạo lại để phục hồi.
 * @note Xóa lượt nhập và lấy now_ms làm mốc ban đầu.
 */
lock_state_t keypad_lock_init(uint32_t now_ms);

/**
 * @brief Cập nhật khóa theo sự kiện phím từ bộ lọc K2.
 * @param event Sự kiện NONE, PRESS (kèm ký tự) hoặc INVALID.
 * @param now_ms Thời gian hiện tại (ms), dùng phép trừ unsigned.
 * @return Trạng thái theo lệnh servo, chưa có phản hồi vị trí cơ khí.
 * @note Quy ước nhập:
 *       - '0'..'9': thêm vào bộ đệm nếu còn chỗ; số thứ 5 trở đi làm hỏng lượt.
 *       - '*': xóa lượt nhập hiện tại.
 *       - '#': xác nhận mã; đúng 4 số, không lỗi và khớp "1234" thì mở khóa
 *              trong 5000 ms; sau đó luôn xóa lượt nhập.
 *       - 'A'..'D' hoặc sự kiện INVALID: đánh dấu lượt nhập bị hỏng.
 *       - GAP hủy mã dở. Đủ 10000 ms không thao tác cũng xóa lượt dở.
 *       - Gọi đều cả khi NONE. Phím trùng lần tự khóa bị bỏ qua.
 */
lock_state_t keypad_lock_update_event(keypad_event_t event, uint32_t now_ms);

/**
 * @brief Lấy trạng thái khóa hiện tại.
 */
lock_state_t keypad_lock_get_state(void);
/** @brief Hủy PIN dở và yêu cầu khóa, không cho phép mở qua kênh này. */
lock_state_t keypad_lock_close(void);

#endif /* MODULES_KEYPAD_LOCK_H_ */
