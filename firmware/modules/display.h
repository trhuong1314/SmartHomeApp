/** @file display.h
 * @brief Bố trí thông tin chung của mô hình lên hai dòng LCD.
 */
#ifndef MODULES_DISPLAY_H
#define MODULES_DISPLAY_H
#include "lcd2004.h"
#include "bt_protocol.h"
/** @brief Kết xuất 32 ký tự ASCII. Ô trống được điền khoảng trắng. */
void display_render(lcd_screen_t *screen, const bt_status_t *state);
#endif
