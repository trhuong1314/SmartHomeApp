/*
 * servo.h
 *
 *  Created on: 9 thg 12, 2026
 *      Author: truong
 */

#ifndef DRIVERS_SERVO_H_
#define DRIVERS_SERVO_H_

#include <stdint.h>

typedef enum {
    SERVO_OK = 0,
    SERVO_INVALID_ARG,
    SERVO_INVALID_CLOCK,
    SERVO_NOT_INITIALIZED
} servo_status_t;

typedef struct {
    uint32_t timer_hz;   /* Clock thực cấp cho TIM4 (Hz) */
    uint32_t period_us;  /* Chu kỳ PWM (us), bộ đếm cố định 1 MHz */
    uint32_t min_us;     /* Độ rộng xung nhỏ nhất cho phép (us) */
    uint32_t max_us;     /* Độ rộng xung lớn nhất cho phép (us) */
} servo_config_t;

/**
 * @brief Khởi tạo PB8/TIM4_CH3 và nạp cấu hình PWM.
 * @param cfg Cấu hình clock, chu kỳ và giới hạn xung; phải hợp lệ.
 * @return SERVO_OK khi thành công; SERVO_INVALID_ARG hoặc SERVO_INVALID_CLOCK
 *         nếu cấu hình sai (không thay đổi phần cứng hiện có).
 * @note TIM4 dùng riêng. timer_hz phải là bội nguyên 1 MHz, tối đa 72 MHz.
 *       0 < min_us < max_us < period_us <= 65536. Init lỗi giữ cấu hình trước.
 *       Sau khi init, CCR3 = 0 (chưa phát xung) cho tới lệnh pulse hợp lệ đầu tiên.
 */
servo_status_t servo_init_config(const servo_config_t *cfg);

/**
 * @brief Đặt độ rộng xung PWM cho kênh CH3.
 * @param pulse_us Độ rộng xung (us), phải nằm trong [min_us, max_us].
 * @note Ghi preload, xung đổi ở kỳ cập nhật sau. Không xác nhận vị trí trục.
 * @return SERVO_OK nếu đã ghi CCR3; SERVO_NOT_INITIALIZED nếu chưa init;
 *         SERVO_INVALID_ARG nếu giá trị âm hoặc ngoài dải (không ghi CCR3).
 */
servo_status_t servo_set_pulse_us(int32_t pulse_us);

#endif /* DRIVERS_SERVO_H_ */
