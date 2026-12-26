/** @file oled_ssd1306.h
 * @brief Driver OLED 0.96 inch 128x64 (SSD1306) qua I2C2, không chặn CPU.
 */
#ifndef DRIVERS_OLED_SSD1306_H
#define DRIVERS_OLED_SSD1306_H

#include "i2c2.h"
#include <stdbool.h>
#include <stdint.h>

#define OLED_ROWS 8U   /* 8 page (64 pixel dọc), mỗi dòng cao 8 pixel. */
#define OLED_COLS 21U  /* 21 ký tự x 6 pixel = 126 pixel (vừa khung 128 pixel). */

typedef struct {
    char cell[OLED_ROWS][OLED_COLS];
} oled_screen_t;

typedef struct {
    uint32_t errors;
    i2c2_result_t last_error;
    uint8_t address;
    bool ready;
} oled_status_t;

/**
 * @brief Đặt lại trạng thái khởi tạo OLED, không phát giao dịch I2C2 trong hàm này.
 * @param now_ms Mốc thời gian hệ thống (ms) để chờ ổn định nguồn OLED.
 */
void oled_ssd1306_init(uint32_t now_ms);

/**
 * @brief Tiến tối đa một giao dịch I2C2 mỗi lượt gọi (khởi tạo, xóa hoặc cập nhật ô).
 * @param now_ms Mốc thời gian hệ thống (ms).
 * @param screen Bộ đệm ký tự đích cần hiển thị; phải hợp lệ suốt lời gọi.
 */
void oled_ssd1306_poll(uint32_t now_ms, const oled_screen_t *screen);

/**
 * @brief Đọc bản chụp trạng thái hiện tại của driver OLED.
 * @return Cấu trúc trạng thái gồm địa chỉ 7-bit, cờ sẵn sàng và số lỗi bus.
 */
oled_status_t oled_ssd1306_status(void);

#endif
