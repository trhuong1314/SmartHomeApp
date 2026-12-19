/** @file lcd2004.c
 * @brief Khởi tạo từng bước và chỉ ghi ô thay đổi.
 */
#include "lcd2004.h"
#include "clock_ms.h"
#include <string.h>

/* Giả định backpack thông dụng P0=RS P1=RW P2=E P3=BL P4..7=D4..7. */
#define LCD_RS 0x01U
#define LCD_E  0x04U
#define LCD_BL 0x08U
#define LCD_DDRAM 0x80U
#define LCD_RETRY_MS 2000U
#define LCD_CHECK_MS 1000U
#define LCD_CELLS (LCD_ROWS * LCD_COLS)
static const uint8_t addresses[] = {0x27U, 0x3FU};
static const uint8_t row_addr[LCD_ROWS] = { 0x00U, 0x40U };
/* Bốn phần tử đầu chỉ gửi nibble cao. Sau đó 4 bit, tắt, xóa, tăng, bật. */
static const uint8_t setup[] = {0x30U,0x30U,0x30U,0x20U,0x28U,0x08U,0x01U,0x06U,0x0CU};
static const uint8_t settle_ms[] = {6U,2U,2U,2U,2U,2U,4U,2U,2U};
static lcd_status_t status;
static lcd_screen_t shown;
static unsigned probe, step, scan;
static uint32_t delay_ms, since_ms;
static uint32_t last_write_ms;
static uint8_t cursor;

static void wait_next(uint32_t ms)
{
    since_ms = timebase_now_ms();
    delay_ms = ms;
}

static i2c2_result_t send_byte(uint8_t b, bool data, bool half)
{
    const uint8_t mode = LCD_BL | (data ? LCD_RS : 0U);
    const uint8_t hi = (b & 0xF0U) | mode;
    const uint8_t lo = (uint8_t)(b << 4U) | mode;
    /* Đặt dữ liệu trước cạnh lên E, giữ qua cạnh xuống. RW luôn thấp. */
    const uint8_t bytes[] = {hi, hi | LCD_E, hi, lo, lo | LCD_E, lo};
    return i2c2_write(status.address, bytes, half ? 3U : 6U);
}

void lcd2004_init(uint32_t now_ms)
{
    status = (lcd_status_t){0};
    probe = step = scan = 0U;
    since_ms = now_ms;
    delay_ms = 55U;
    cursor = UINT8_MAX;
}

lcd_status_t lcd2004_status(void) { return status; }

void lcd2004_poll(uint32_t now_ms, const lcd_screen_t *screen)
{
    if (!screen || now_ms - since_ms < delay_ms) return;
    i2c2_result_t r = I2C2_OK;
    if (!status.address) {
        r = i2c2_write(addresses[probe], NULL, 0U);
        if (r == I2C2_OK) {
            status.address = addresses[probe];
            step = 0U;
            return;
        }
        if (r == I2C2_NACK && ++probe < sizeof addresses) return;
    } else if (step < sizeof setup) {
        r = send_byte(setup[step], false, step < 4U);
        if (r == I2C2_OK) wait_next(settle_ms[step++]);
    } else {
        if (!status.ready) {
            /* CLEAR đã hoàn tất. LCD đang chứa toàn dấu cách. */
            memset(&shown, ' ', sizeof shown);
            scan = 0U;
            cursor = UINT8_MAX;
            status.ready = true;
            last_write_ms = now_ms;
        }
        for (unsigned n = 0; n < LCD_CELLS; ++n) {
            const unsigned y = scan / LCD_COLS, x = scan % LCD_COLS;
            const char ch = screen->cell[y][x];
            if (shown.cell[y][x] != ch) {
                last_write_ms = now_ms;
                const uint8_t addr = row_addr[y] + x;
                if (cursor != addr) {
                    r = send_byte(LCD_DDRAM | addr, false, false);
                    if (r == I2C2_OK) cursor = addr;
                } else {
                    r = send_byte((uint8_t)ch, true, false);
                    if (r == I2C2_OK) {
                        shown.cell[y][x] = ch;
                        ++cursor;
                        scan = (scan + 1U) % LCD_CELLS;
                    }
                }
                break;
            }
            scan = (scan + 1U) % LCD_CELLS;
        }
        /* Phát hiện rút màn hình cả khi nội dung không thay đổi. */
        if (now_ms - last_write_ms >= LCD_CHECK_MS) {
            last_write_ms = now_ms;
            r = i2c2_write(status.address, NULL, 0U);
        }
    }
    if (r != I2C2_OK) {
        status.last_error = r;
        ++status.errors;
        status.ready = false;
        status.address = 0U;
        probe = 0U;
        wait_next(LCD_RETRY_MS);
    }
}
