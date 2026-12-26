/** @file stepper_tim.h
 * @brief Chuẩn bị GPIO và bộ định thời cho động cơ rèm.
 */
#ifndef DRIVERS_STEPPER_TIM_H
#define DRIVERS_STEPPER_TIM_H
#include <stdint.h>
#include <stdbool.h>

/**
 * @brief Chuyển từ JTAG sang SWD và đưa bốn tín hiệu H4 về thấp.
 * @pre Gọi một lần lúc boot, trước khi chạy timer hoặc task điều khiển rèm.
 * @note Không gọi lại khi đang giữ tải vì cả bốn cuộn sẽ mất dòng.
 */
void stepper_gpio_init(void);

/** @brief Chuẩn bị TIM2 đếm theo µs, giữ bộ đếm và ngắt tắt.
 * @pre Gọi một lần lúc boot sau khi chuẩn bị H4. TIM2 dùng riêng.
 * @param timer_hz Clock đầu vào TIM2 sau hệ số nhân APB1.
 * @param period_us Khoảng giữa hai lần chuyển pha, 2..65536 µs về mặt timer.
 * @return false nếu không chia đúng 1 MHz hoặc chu kỳ ngoài miền timer.
 * @note Miền timer không phải miền tốc độ cho phép của động cơ.
 */
bool stepper_tim_init(uint32_t timer_hz, uint32_t period_us);

typedef enum { STEP_UP, STEP_DOWN } step_direction_t;
typedef enum {
    STEP_DISABLED, STEP_IDLE, STEP_RUNNING, STEP_DONE, STEP_STOPPED
} step_state_t;

typedef struct {
    step_state_t state;
    step_direction_t direction;
    uint32_t remaining;
    uint8_t phase;
} step_snapshot_t;

/** @brief Xác nhận dây A..D theo số chân H4 và chiều tăng pha. Gọi khi boot. */
bool stepper_configure(const uint8_t pins[4], bool forward_is_down);
/** @brief Phát hữu hạn, trả false khi bận, thiếu cấu hình hoặc lệnh không hợp lệ.
 * @param direction Chiều cơ học, đã đối chiếu với thứ tự cuộn.
 * @param steps Số lần đổi pha, không tính lần cấp dòng ban đầu.
 */
bool stepper_start(step_direction_t direction, uint32_t steps);
/** @brief Dừng và nhả dòng. Chỉ dùng với cơ cấu tự giữ được tải. */
void stepper_stop(void);
/** @brief Đọc đồng nhất các trường do ngắt cập nhật. */
step_snapshot_t stepper_snapshot(void);
/** @brief Xử lý một sự kiện cập nhật của TIM2. */
void TIM2_IRQHandler(void);

#endif

