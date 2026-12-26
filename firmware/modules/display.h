/** @file display.h
 * @brief Bố trí đầy đủ thông số Smart Home lên 8 dòng OLED 0.96 inch (128x64).
 */
#ifndef MODULES_DISPLAY_H
#define MODULES_DISPLAY_H

#include "oled_ssd1306.h"
#include "bt_protocol.h"

/** @brief Kết xuất 8x21 ký tự ASCII đầy đủ thông số. Ô trống điền khoảng trắng. */
void display_render(oled_screen_t *screen, const bt_status_t *state);

#endif
