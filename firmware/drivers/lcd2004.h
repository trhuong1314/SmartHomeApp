/** @file lcd2004.h
 * @brief HD44780 tương thích 16x2 qua PCF8574, ghi 4 bit.
 */
#ifndef LCD2004_H
#define LCD2004_H

#include "i2c2.h"
#include <stdbool.h>

#define LCD_ROWS 2U
#define LCD_COLS 16U

typedef struct { char cell[LCD_ROWS][LCD_COLS]; } lcd_screen_t;
typedef struct {
    uint32_t errors;
    i2c2_result_t last_error;
    uint8_t address;
    bool ready;
} lcd_status_t;

/** @brief Bắt đầu lịch khởi tạo, không đợi LCD trong hàm này. */
void lcd2004_init(uint32_t now_ms);

/** @brief Mỗi lượt phát tối đa một giao dịch, khung đích tồn tại suốt lời gọi. */
void lcd2004_poll(uint32_t now_ms, const lcd_screen_t *screen);

/** @brief Đọc trạng thái ở chính task sở hữu LCD. */
lcd_status_t lcd2004_status(void);

#endif
