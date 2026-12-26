/** @file display.c
 * @brief Kết xuất đầy đủ thông số hệ thống lên bố cục 8x21 ký tự OLED SSD1306.
 */
#include "display.h"
#include <string.h>

static void put(char *row, unsigned at, const char *text)
{
    while (at < OLED_COLS && *text) {
        row[at++] = *text++;
    }
}

/* Ghi số không dấu căn phải kết thúc trước vị trí end, width ký tự cho "--". */
static void number_right(char *row, unsigned end, uint16_t value, bool valid, unsigned dash_len)
{
    if (!valid) {
        for (unsigned i = 0U; i < dash_len && end > 0U; ++i) {
            row[--end] = '-';
        }
        return;
    }
    do {
        if (end == 0U) break;
        row[--end] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);
}

static const char *curtain_label(const char *state)
{
    if (!state) return "--";
    if (!strcmp(state, "OPENED"))   return "MO";
    if (!strcmp(state, "CLOSED"))   return "DONG";
    if (!strcmp(state, "OPENING"))  return "MO..";
    if (!strcmp(state, "CLOSING"))  return "DG..";
    if (!strcmp(state, "JOGGING"))  return "NHIC";
    if (!strcmp(state, "PAUSED"))   return "DUNG";
    if (!strcmp(state, "UNSET"))    return "CHUA";
    if (!strcmp(state, "DISABLED")) return "TAT";
    if (!strcmp(state, "FAULT"))    return "LOI";
    return "--";
}

static const char *door_label(const char *lock)
{
    if (!lock) return "LOI";
    if (!strcmp(lock, "ON"))  return "KHOA";
    if (!strcmp(lock, "OFF")) return "MO";
    return "LOI";
}

void display_render(oled_screen_t *screen, const bt_status_t *s)
{
    if (!screen || !s) return;

    memset(screen, ' ', sizeof(*screen));

    /* Dòng 0-1 (dải màu vàng trên OLED 2 màu): Tiêu đề / Cảnh báo khẩn. */
    if (s->alarm) {
        put(screen->cell[0], 3U, "!! GAS ALARM !!");
        put(screen->cell[1], 2U, "COI:BAT  QUAT:BAT");
    } else {
        put(screen->cell[0], 2U, "SMART HOME STM32");
        put(screen->cell[1], 0U, "---------------------");
    }

    /* Dòng 2: Nhiệt độ & Độ ẩm DHT11. */
    put(screen->cell[2], 0U, "T:   C   RH:   %");
    number_right(screen->cell[2], 5U, s->temp, s->dht_valid, 2U);
    number_right(screen->cell[2], 15U, s->humidity, s->dht_valid, 2U);

    /* Dòng 3: Cường độ ánh sáng BH1750. */
    put(screen->cell[3], 0U, "Lux :      lx");
    number_right(screen->cell[3], 10U, s->lux, s->lux_valid, 3U);

    /* Dòng 4: Cảm biến khí gas MQ-2 (ADC 0..4095) & trạng thái. */
    put(screen->cell[4], 0U, "Gas :");
    number_right(screen->cell[4], 10U, s->gas_raw, s->gas_valid, 4U);
    put(screen->cell[4], 12U, s->alarm ? "[ALARM]" : (s->gas_valid ? "[OK]" : "[WAIT]"));

    /* Dòng 5: Trạng thái khóa cửa Servo SG90. */
    put(screen->cell[5], 0U, "Cua :");
    put(screen->cell[5], 6U, door_label(s->lock));

    /* Dòng 6: Trạng thái rèm, phần trăm mở và chế độ AUTO/MAN. */
    put(screen->cell[6], 0U, "Rem :");
    put(screen->cell[6], 6U, curtain_label(s->curtain));
    if (s->position_known) {
        number_right(screen->cell[6], 14U, s->percent, true, 2U);
        put(screen->cell[6], 14U, "%");
    } else {
        put(screen->cell[6], 11U, "---%");
    }
    put(screen->cell[6], 16U, s->automatic ? "AUTO" : "MAN");

    /* Dòng 7: Trạng thái quạt hút & còi báo động. */
    put(screen->cell[7], 0U, s->alarm ? "Quat:BAT  Coi:BAT" : "Quat:TAT  Coi:TAT");
}
