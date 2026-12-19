/*
 * keypad.h
 *
 *  Created on: 9 thg 12, 2026
 *      Author: truong
 */

#ifndef DRIVERS_KEYPAD_H_
#define DRIVERS_KEYPAD_H_

#include <stdbool.h>
#include <stdint.h>

/* Kích thước logic của khung. Mapping GPIO nằm trong keypad.c. */
#define KEYPAD_LINE_COUNT       4U
#define KEYPAD_COLUMN_COUNT     4U

typedef enum {
    KEYPAD_EVENT_NONE = 0,
    KEYPAD_EVENT_PRESS,
    KEYPAD_EVENT_INVALID,  /**< Nhiều phím hoặc đổi phím khi chưa nhả. */
    KEYPAD_EVENT_GAP       /**< Mất lịch, bỏ khung và lượt PIN dở. */
} keypad_event_type_t;

typedef struct {
    keypad_event_type_t type;
    char key;
} keypad_event_t;

/**
 * @brief Khởi tạo PA0-PA3 output open-drain, PA4-PA7 input pull-up.
 * @note Chỉ cấu hình PA0-PA7 trong GPIOA_CRL; không đụng CRH (PA8-PA15).
 *       Sau init, nhả toàn bộ hàng và chọn sẵn hàng 0 cho lượt quét đầu.
 */
void keypad_init(void);

/**
 * @brief Quét một bước (một hàng) không chặn.
 * @param frame Con trỏ nhận mặt nạ 16 bit khi hàm trả true.
 *              Bit 1 = phím đang nhấn; mỗi hàng chiếm 4 bit:
 *              hàng 0 ở [3:0], hàng 1 ở [7:4], hàng 2 ở [11:8], hàng 3 ở [15:12].
 * @return true khi đủ 4 hàng. Nếu false, không ghi kết quả. NULL không làm tiến hàng.
 * @note Gọi định kỳ (ví dụ 1 ms/lần) từ main/task. Chỉ một nơi sở hữu trạng thái quét.
 */
bool keypad_scan_step(uint16_t *frame);

/**
 * @brief Giải mã một khung hoàn chỉnh, không đọc GPIO hay lọc dội.
 * @return Ký tự nếu đúng một bit, '\0' nếu trống hoặc nhiều bit.
 * @note Chỉ frame == 0 mới có nghĩa là toàn bộ bàn phím đã nhả.
 */
char keypad_decode_frame(uint16_t frame);

/**
 * @brief Lọc một khung quét hoàn chỉnh để phát sự kiện phím.
 * @param frame  Mặt nạ 16 bit từ keypad_scan_step() (chỉ gọi khi hàm đó trả true).
 * @param now_ms Thời gian hiện tại (ms), cùng nguồn với lịch gọi quét.
 * @return Sự kiện NONE, PRESS kèm ký tự, hoặc INVALID (key = '\0').
 * @note Chỉ gọi đúng một lần cho mỗi khung hoàn chỉnh. Ký tự '0' là dữ liệu hợp lệ.
 */
keypad_event_t keypad_filter_frame(uint16_t frame, uint32_t now_ms);

/**
 * @brief Quét một hàng mỗi lần gọi theo lịch 1 ms, lọc khi đủ khung.
 * @return NONE, PRESS, INVALID hoặc GAP khi quá 12 ms cho một lượt quét.
 * @note Một nơi duy nhất gọi sau keypad_init(). Không gọi xen kẽ API quét thô.
 *       Dùng cùng nguồn ms, không gọi bù các bước đã lỡ.
 */
keypad_event_t keypad_poll(uint32_t now_ms);

#endif /* DRIVERS_KEYPAD_H_ */
