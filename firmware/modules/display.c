/** @file display.c
 * @brief Tách nội dung hiển thị khỏi giao thức điện LCD.
 */
#include "display.h"
#include <string.h>

static void put(char *row, unsigned at, const char *text)
{
    while (at < LCD_COLS && *text) row[at++] = *text++;
}

static void number(char *row, unsigned end, uint16_t value, bool valid)
{
    if (!valid) {
        put(row, end - 2U, "--");
        return;
    }
    do {
        row[--end] = (char)('0' + value % 10U);
        value /= 10U;
    } while (value && end);
}

static const char *curtain_code(const char *state)
{
    if (!state) return "--";
    if (!strcmp(state, "OPENED"))   return "OP";
    if (!strcmp(state, "CLOSED"))   return "CL";
    if (!strcmp(state, "OPENING"))  return "UP";
    if (!strcmp(state, "CLOSING"))  return "DN";
    if (!strcmp(state, "JOGGING"))  return "JG";
    if (!strcmp(state, "PAUSED"))   return "PS";
    if (!strcmp(state, "UNSET"))    return "--";
    if (!strcmp(state, "DISABLED")) return "DS";
    if (!strcmp(state, "FAULT"))    return "ER";
    return "--";
}

void display_render(lcd_screen_t *screen, const bt_status_t *s)
{
    if (!screen || !s) return;

    memset(screen, ' ', sizeof *screen);

    char *row = screen->cell[0];
    if (s->alarm) {
        put(row, 0U, "!! GAS ALARM !!");
    } else {
        put(row, 0U, "T:   C   RH:   %");
        number(row, 5U, s->temp, s->dht_valid);
        number(row, 15U, s->humidity, s->dht_valid);
    }

    row = screen->cell[1];
    put(row, 0U, "D:");
    put(row, 2U, s->lock && !strcmp(s->lock, "ON")  ? "LCK" :
                 s->lock && !strcmp(s->lock, "OFF") ? "OPN" : "ERR");
    put(row, 6U, s->alarm ? "F:ON" : "F:OFF");
    put(row, 12U, "C:");
    put(row, 14U, curtain_code(s->curtain));
}
