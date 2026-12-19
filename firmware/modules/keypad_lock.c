/*
 * keypad_lock.c
 *
 *  Created on: 9 thg 12, 2026
 *      Author: truong
 */

#include "keypad_lock.h"
#include "servo.h"
#include <stddef.h> /* SỬA: size_t cho độ dài và chỉ số mảng. */

#define UNLOCK_TIMEOUT_MS   5000UL
#define INPUT_TIMEOUT_MS    10000UL

/* S2: hai xung thử, phải đo lại trước khi lắp vào chốt. */
#define LOCK_PULSE_US       1000
#define UNLOCK_PULSE_US     1500

static const char password[] = "1234";
#define PASSWORD_LENGTH     (sizeof(password) - 1U)

static char current_input[PASSWORD_LENGTH];
static size_t input_index;
static bool input_invalid;

static uint32_t last_input_ms;
static uint32_t unlock_time_ms;

static lock_state_t current_state = LOCK_STATE_FAULT;

static void reset_input(void)
{
    input_index = 0U;
    input_invalid = false;
    for (size_t i = 0U; i < PASSWORD_LENGTH; ++i) {
        current_input[i] = '\0';
    }
}

static bool password_matches(void)
{
    if (input_invalid) {
        return false;
    }
    if (input_index != PASSWORD_LENGTH) {
        return false;
    }
    for (size_t i = 0U; i < PASSWORD_LENGTH; ++i) {
        if (current_input[i] != password[i]) {
            return false;
        }
    }
    return true;
}

static void append_digit(char digit)
{
    if (input_invalid) {
        return;
    }
    if (input_index >= PASSWORD_LENGTH) {
        /* Loại cả lượt, không chấp nhận tiền tố đúng của mã quá dài. */
        input_invalid = true;
        return;
    }
    current_input[input_index++] = digit;
}

/* Chỉ ghi nhận trạng thái lệnh nếu driver chấp nhận độ rộng xung. */
static lock_state_t command_lock(void)
{
    return servo_set_pulse_us(LOCK_PULSE_US) == SERVO_OK
        ? LOCK_STATE_LOCKED : LOCK_STATE_FAULT;
}

lock_state_t keypad_lock_init(uint32_t now_ms)
{
    reset_input();
    last_input_ms = now_ms;
    unlock_time_ms = now_ms;
    current_state = command_lock();
    return current_state;
}

lock_state_t keypad_lock_update_event(keypad_event_t event, uint32_t now_ms)
{
    /* Lỗi cấu hình cần khởi tạo lại. Không lặp lệnh lỗi mỗi mili giây. */
    if (current_state == LOCK_STATE_FAULT) {
        return current_state;
    }
    /* Tự khóa kể cả khi không có phím, chỉ gửi lệnh lúc đổi trạng thái. */
    if (current_state == LOCK_STATE_UNLOCKED) {
        if ((uint32_t)(now_ms - unlock_time_ms) >= UNLOCK_TIMEOUT_MS) {
            current_state = command_lock();
        }
        /* Khi đang mở, bỏ qua mọi phím và không gia hạn thời gian mở */
        return current_state;
    }

    /* SỬA: hết hạn trước khi xét phím mới. NONE không gia hạn PIN. */
    if ((input_index != 0U || input_invalid) &&
        (uint32_t)(now_ms - last_input_ms) >= INPUT_TIMEOUT_MS) {
        reset_input();
    }

    if (event.type == KEYPAD_EVENT_NONE) {
        return current_state;
    }
    last_input_ms = now_ms;
    switch (event.type) {
    case KEYPAD_EVENT_GAP:
        /* Mất mẫu: bỏ mã dở, không ghép hai đoạn PIN qua khoảng trống. */
        reset_input();
        break;
    case KEYPAD_EVENT_PRESS:
        if (event.key >= '0' && event.key <= '9') {
            append_digit(event.key);
        } else if (event.key == '*') {
            reset_input();
        } else if (event.key == '#') {
            if (password_matches()) {
                if (servo_set_pulse_us(UNLOCK_PULSE_US) == SERVO_OK) {
                    current_state = LOCK_STATE_UNLOCKED;
                    unlock_time_ms = now_ms;
                } else {
                    current_state = LOCK_STATE_FAULT;
                }
            }
            /* Dù đúng hay sai, xác nhận xong đều xóa lượt nhập */
            reset_input();
        } else {
            /* A-D hoặc ký tự chưa gán làm hỏng lượt nhập */
            input_invalid = true;
        }
        break;

    case KEYPAD_EVENT_INVALID:
    default:
        /* Nhiều phím hoặc loại sự kiện lạ làm hỏng cả lượt. */
        input_invalid = true;
        break;
    }

    return current_state;
}

lock_state_t keypad_lock_get_state(void)
{
    return current_state;
}

lock_state_t keypad_lock_close(void)
{
    reset_input();
    if (current_state == LOCK_STATE_UNLOCKED) current_state = command_lock();
    return current_state;
}
