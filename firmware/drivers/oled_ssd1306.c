/** @file oled_ssd1306.c
 * @brief Khởi tạo từng bước SSD1306 128x64 (Page Addressing Mode) và chỉ ghi ký tự thay đổi.
 */
#include "oled_ssd1306.h"
#include <string.h>

/* Control byte giao thức I2C SSD1306 (Datasheet SSD1306 mục 8.1.5.2). */
#define OLED_CTRL_CMD          0x00U
#define OLED_CTRL_DATA         0x40U

/* Thông số hình học màn hình 128x64 và bố cục chữ 5x7 + 1 cột cách. */
#define OLED_WIDTH_PX          128U
#define OLED_GLYPH_W           5U
#define OLED_CHAR_STEP_PX      6U
#define OLED_LEFT_MARGIN_PX    1U
#define OLED_CLEAR_CHUNK_PX    16U
#define OLED_CLEAR_CHUNKS_PAGE (OLED_WIDTH_PX / OLED_CLEAR_CHUNK_PX)
#define OLED_CLEAR_TOTAL       (OLED_ROWS * OLED_CLEAR_CHUNKS_PAGE)
#define OLED_CELLS             (OLED_ROWS * OLED_COLS)

/* Mốc chờ ổn định nguồn, thử lại khi lỗi bus và kiểm tra kết nối định kỳ. */
#define OLED_BOOT_WAIT_MS      55U
#define OLED_RETRY_MS          2000U
#define OLED_CHECK_MS          1000U

/* Địa chỉ I2C 7-bit của SSD1306: 0x3C (SA0=0 mặc định) và 0x3D (SA0=1). */
static const uint8_t addresses[] = {0x3CU, 0x3DU};

/* Chuỗi lệnh khởi tạo SSD1306 128x64, tắt màn hình trong lúc xóa GDDRAM. */
typedef struct {
    uint8_t len;
    uint8_t cmd[2];
} oled_cmd_step_t;

static const oled_cmd_step_t init_steps[] = {
    {1U, {0xAEU, 0x00U}}, /* Display OFF */
    {2U, {0xD5U, 0x80U}}, /* Display clock divide / oscillator freq */
    {2U, {0xA8U, 0x3FU}}, /* Multiplex ratio = 64 (0x3F) */
    {2U, {0xD3U, 0x00U}}, /* Display offset = 0 */
    {1U, {0x40U, 0x00U}}, /* Start line = 0 */
    {2U, {0x8DU, 0x14U}}, /* Charge pump ON (bắt buộc cho OLED 0.96") */
    {2U, {0x20U, 0x02U}}, /* Memory addressing mode = Page Addressing */
    {1U, {0xA1U, 0x00U}}, /* Segment re-map: col 127 -> SEG0 */
    {1U, {0xC8U, 0x00U}}, /* COM output scan direction: COM63 -> COM0 */
    {2U, {0xDAU, 0x12U}}, /* COM pins hardware config: 128x64 alternative */
    {2U, {0x81U, 0xCFU}}, /* Contrast control */
    {2U, {0xD9U, 0xF1U}}, /* Pre-charge period */
    {2U, {0xDBU, 0x40U}}, /* VCOMH deselect level */
    {1U, {0xA4U, 0x00U}}, /* Resume display to GDDRAM content */
    {1U, {0xA6U, 0x00U}}, /* Normal display (không đảo màu) */
    {1U, {0x2EU, 0x00U}}, /* Deactivate scroll */
};

#define OLED_INIT_COUNT ((unsigned)(sizeof(init_steps) / sizeof(init_steps[0])))

/* Font ASCII chuẩn 5x7 (mã 0x20..0x7E), mỗi byte biểu diễn 1 cột 8 pixel dọc (LSB ở trên). */
static const uint8_t font5x7[95][OLED_GLYPH_W] = {
    {0x00U, 0x00U, 0x00U, 0x00U, 0x00U}, /* ' ' 0x20 */
    {0x00U, 0x00U, 0x5FU, 0x00U, 0x00U}, /* '!' */
    {0x00U, 0x07U, 0x00U, 0x07U, 0x00U}, /* '"' */
    {0x14U, 0x7FU, 0x14U, 0x7FU, 0x14U}, /* '#' */
    {0x24U, 0x2AU, 0x7FU, 0x2AU, 0x12U}, /* '$' */
    {0x23U, 0x13U, 0x08U, 0x64U, 0x62U}, /* '%' */
    {0x36U, 0x49U, 0x55U, 0x22U, 0x50U}, /* '&' */
    {0x00U, 0x05U, 0x03U, 0x00U, 0x00U}, /* ''' */
    {0x00U, 0x1CU, 0x22U, 0x41U, 0x00U}, /* '(' */
    {0x00U, 0x41U, 0x22U, 0x1CU, 0x00U}, /* ')' */
    {0x14U, 0x08U, 0x3EU, 0x08U, 0x14U}, /* '*' */
    {0x08U, 0x08U, 0x3EU, 0x08U, 0x08U}, /* '+' */
    {0x00U, 0x50U, 0x30U, 0x00U, 0x00U}, /* ',' */
    {0x08U, 0x08U, 0x08U, 0x08U, 0x08U}, /* '-' */
    {0x00U, 0x60U, 0x60U, 0x00U, 0x00U}, /* '.' */
    {0x20U, 0x10U, 0x08U, 0x04U, 0x02U}, /* '/' */
    {0x3EU, 0x51U, 0x49U, 0x45U, 0x3EU}, /* '0' */
    {0x00U, 0x42U, 0x7FU, 0x40U, 0x00U}, /* '1' */
    {0x42U, 0x61U, 0x51U, 0x49U, 0x46U}, /* '2' */
    {0x21U, 0x41U, 0x45U, 0x4BU, 0x31U}, /* '3' */
    {0x18U, 0x14U, 0x12U, 0x7FU, 0x10U}, /* '4' */
    {0x27U, 0x45U, 0x45U, 0x45U, 0x39U}, /* '5' */
    {0x3CU, 0x4AU, 0x49U, 0x49U, 0x30U}, /* '6' */
    {0x01U, 0x71U, 0x09U, 0x05U, 0x03U}, /* '7' */
    {0x36U, 0x49U, 0x49U, 0x49U, 0x36U}, /* '8' */
    {0x06U, 0x49U, 0x49U, 0x29U, 0x1EU}, /* '9' */
    {0x00U, 0x36U, 0x36U, 0x00U, 0x00U}, /* ':' */
    {0x00U, 0x56U, 0x36U, 0x00U, 0x00U}, /* ';' */
    {0x08U, 0x14U, 0x22U, 0x41U, 0x00U}, /* '<' */
    {0x14U, 0x14U, 0x14U, 0x14U, 0x14U}, /* '=' */
    {0x00U, 0x41U, 0x22U, 0x14U, 0x08U}, /* '>' */
    {0x02U, 0x01U, 0x51U, 0x09U, 0x06U}, /* '?' */
    {0x32U, 0x49U, 0x79U, 0x41U, 0x3EU}, /* '@' */
    {0x7EU, 0x11U, 0x11U, 0x11U, 0x7EU}, /* 'A' */
    {0x7FU, 0x49U, 0x49U, 0x49U, 0x36U}, /* 'B' */
    {0x3EU, 0x41U, 0x41U, 0x41U, 0x22U}, /* 'C' */
    {0x7FU, 0x41U, 0x41U, 0x22U, 0x1CU}, /* 'D' */
    {0x7FU, 0x49U, 0x49U, 0x49U, 0x41U}, /* 'E' */
    {0x7FU, 0x09U, 0x09U, 0x09U, 0x01U}, /* 'F' */
    {0x3EU, 0x41U, 0x49U, 0x49U, 0x7AU}, /* 'G' */
    {0x7FU, 0x08U, 0x08U, 0x08U, 0x7FU}, /* 'H' */
    {0x00U, 0x41U, 0x7FU, 0x41U, 0x00U}, /* 'I' */
    {0x20U, 0x40U, 0x41U, 0x3FU, 0x01U}, /* 'J' */
    {0x7FU, 0x08U, 0x14U, 0x22U, 0x41U}, /* 'K' */
    {0x7FU, 0x40U, 0x40U, 0x40U, 0x40U}, /* 'L' */
    {0x7FU, 0x02U, 0x0CU, 0x02U, 0x7FU}, /* 'M' */
    {0x7FU, 0x04U, 0x08U, 0x10U, 0x7FU}, /* 'N' */
    {0x3EU, 0x41U, 0x41U, 0x41U, 0x3EU}, /* 'O' */
    {0x7FU, 0x09U, 0x09U, 0x09U, 0x06U}, /* 'P' */
    {0x3EU, 0x41U, 0x51U, 0x21U, 0x5EU}, /* 'Q' */
    {0x7FU, 0x09U, 0x19U, 0x29U, 0x46U}, /* 'R' */
    {0x46U, 0x49U, 0x49U, 0x49U, 0x31U}, /* 'S' */
    {0x01U, 0x01U, 0x7FU, 0x01U, 0x01U}, /* 'T' */
    {0x3FU, 0x40U, 0x40U, 0x40U, 0x3FU}, /* 'U' */
    {0x1FU, 0x20U, 0x40U, 0x20U, 0x1FU}, /* 'V' */
    {0x3FU, 0x40U, 0x38U, 0x40U, 0x3FU}, /* 'W' */
    {0x63U, 0x14U, 0x08U, 0x14U, 0x63U}, /* 'X' */
    {0x07U, 0x08U, 0x70U, 0x08U, 0x07U}, /* 'Y' */
    {0x61U, 0x51U, 0x49U, 0x45U, 0x43U}, /* 'Z' */
    {0x00U, 0x7FU, 0x41U, 0x41U, 0x00U}, /* '[' */
    {0x02U, 0x04U, 0x08U, 0x10U, 0x20U}, /* '\' */
    {0x00U, 0x41U, 0x41U, 0x7FU, 0x00U}, /* ']' */
    {0x04U, 0x02U, 0x01U, 0x02U, 0x04U}, /* '^' */
    {0x40U, 0x40U, 0x40U, 0x40U, 0x40U}, /* '_' */
    {0x00U, 0x01U, 0x02U, 0x04U, 0x00U}, /* '`' */
    {0x20U, 0x54U, 0x54U, 0x54U, 0x78U}, /* 'a' */
    {0x7FU, 0x48U, 0x44U, 0x44U, 0x38U}, /* 'b' */
    {0x38U, 0x44U, 0x44U, 0x44U, 0x20U}, /* 'c' */
    {0x38U, 0x44U, 0x44U, 0x48U, 0x7FU}, /* 'd' */
    {0x38U, 0x54U, 0x54U, 0x54U, 0x18U}, /* 'e' */
    {0x08U, 0x7EU, 0x09U, 0x01U, 0x02U}, /* 'f' */
    {0x0CU, 0x52U, 0x52U, 0x52U, 0x3EU}, /* 'g' */
    {0x7FU, 0x08U, 0x04U, 0x04U, 0x78U}, /* 'h' */
    {0x00U, 0x44U, 0x7DU, 0x40U, 0x00U}, /* 'i' */
    {0x20U, 0x40U, 0x44U, 0x3DU, 0x00U}, /* 'j' */
    {0x7FU, 0x10U, 0x28U, 0x44U, 0x00U}, /* 'k' */
    {0x00U, 0x41U, 0x7FU, 0x40U, 0x00U}, /* 'l' */
    {0x7CU, 0x04U, 0x18U, 0x04U, 0x78U}, /* 'm' */
    {0x7CU, 0x08U, 0x04U, 0x04U, 0x78U}, /* 'n' */
    {0x38U, 0x44U, 0x44U, 0x44U, 0x38U}, /* 'o' */
    {0x7CU, 0x14U, 0x14U, 0x14U, 0x08U}, /* 'p' */
    {0x08U, 0x14U, 0x14U, 0x18U, 0x7CU}, /* 'q' */
    {0x7CU, 0x08U, 0x04U, 0x04U, 0x08U}, /* 'r' */
    {0x48U, 0x54U, 0x54U, 0x54U, 0x20U}, /* 's' */
    {0x04U, 0x3FU, 0x44U, 0x40U, 0x20U}, /* 't' */
    {0x3CU, 0x40U, 0x40U, 0x20U, 0x7CU}, /* 'u' */
    {0x1CU, 0x20U, 0x40U, 0x20U, 0x1CU}, /* 'v' */
    {0x3CU, 0x40U, 0x30U, 0x40U, 0x3CU}, /* 'w' */
    {0x44U, 0x28U, 0x10U, 0x28U, 0x44U}, /* 'x' */
    {0x0CU, 0x50U, 0x50U, 0x50U, 0x3CU}, /* 'y' */
    {0x44U, 0x64U, 0x54U, 0x4CU, 0x44U}, /* 'z' */
    {0x00U, 0x08U, 0x36U, 0x41U, 0x00U}, /* '{' */
    {0x00U, 0x00U, 0x7FU, 0x00U, 0x00U}, /* '|' */
    {0x00U, 0x41U, 0x36U, 0x08U, 0x00U}, /* '}' */
    {0x10U, 0x08U, 0x08U, 0x10U, 0x08U}, /* '~' 0x7E */
};

typedef enum {
    PHASE_PROBE = 0,
    PHASE_INIT,
    PHASE_CLEAR_POS,
    PHASE_CLEAR_DATA,
    PHASE_DISPLAY_ON,
    PHASE_READY
} oled_phase_t;

static oled_status_t status;
static oled_screen_t shown;
static oled_phase_t phase;
static unsigned probe_idx, init_idx, clear_idx, scan_idx;
static uint8_t cur_page, cur_col;
static uint32_t wait_since_ms, wait_dur_ms, last_write_ms;

static void schedule_wait(uint32_t now_ms, uint32_t dur_ms)
{
    wait_since_ms = now_ms;
    wait_dur_ms = dur_ms;
}

static i2c2_result_t set_cursor(uint8_t page, uint8_t col)
{
    const uint8_t pkt[4] = {
        OLED_CTRL_CMD,
        (uint8_t)(0xB0U | (page & 0x07U)),
        (uint8_t)(0x00U | (col & 0x0FU)),
        (uint8_t)(0x10U | ((col >> 4U) & 0x0FU))
    };
    const i2c2_result_t r = i2c2_write(status.address, pkt, (uint8_t)sizeof(pkt));
    if (r == I2C2_OK) {
        cur_page = page;
        cur_col = col;
    }
    return r;
}

static i2c2_result_t write_char_cell(char ch)
{
    const uint8_t idx = (ch >= ' ' && ch <= '~') ? (uint8_t)(ch - ' ') : 0U;
    uint8_t pkt[1U + OLED_CHAR_STEP_PX];
    pkt[0] = OLED_CTRL_DATA;
    memcpy(&pkt[1], font5x7[idx], OLED_GLYPH_W);
    pkt[1U + OLED_GLYPH_W] = 0x00U; /* 1 cột trống ngăn cách ký tự. */
    const i2c2_result_t r = i2c2_write(status.address, pkt, (uint8_t)sizeof(pkt));
    if (r == I2C2_OK) {
        cur_col = (uint8_t)(cur_col + OLED_CHAR_STEP_PX);
    }
    return r;
}

static i2c2_result_t write_zero_chunk(void)
{
    static const uint8_t zeros[1U + OLED_CLEAR_CHUNK_PX] = {OLED_CTRL_DATA};
    const i2c2_result_t r = i2c2_write(status.address, zeros, (uint8_t)sizeof(zeros));
    if (r == I2C2_OK) {
        cur_col = (uint8_t)(cur_col + OLED_CLEAR_CHUNK_PX);
    }
    return r;
}

void oled_ssd1306_init(uint32_t now_ms)
{
    status = (oled_status_t){0};
    phase = PHASE_PROBE;
    probe_idx = init_idx = clear_idx = scan_idx = 0U;
    cur_page = cur_col = UINT8_MAX;
    last_write_ms = now_ms;
    schedule_wait(now_ms, OLED_BOOT_WAIT_MS);
}

oled_status_t oled_ssd1306_status(void)
{
    return status;
}

void oled_ssd1306_poll(uint32_t now_ms, const oled_screen_t *screen)
{
    if (!screen || (uint32_t)(now_ms - wait_since_ms) < wait_dur_ms) {
        return;
    }

    i2c2_result_t r = I2C2_OK;

    switch (phase) {
    case PHASE_PROBE:
        r = i2c2_write(addresses[probe_idx], NULL, 0U);
        if (r == I2C2_OK) {
            status.address = addresses[probe_idx];
            init_idx = 0U;
            phase = PHASE_INIT;
            return;
        }
        if (r == I2C2_NACK && ++probe_idx < (unsigned)sizeof(addresses)) {
            return;
        }
        break;

    case PHASE_INIT: {
        const oled_cmd_step_t *st = &init_steps[init_idx];
        const uint8_t pkt[3] = {OLED_CTRL_CMD, st->cmd[0], st->cmd[1]};
        r = i2c2_write(status.address, pkt, (uint8_t)(1U + st->len));
        if (r == I2C2_OK && ++init_idx >= OLED_INIT_COUNT) {
            clear_idx = 0U;
            phase = PHASE_CLEAR_POS;
        }
        break;
    }

    case PHASE_CLEAR_POS: {
        const uint8_t page = (uint8_t)(clear_idx / OLED_CLEAR_CHUNKS_PAGE);
        r = set_cursor(page, 0U);
        if (r == I2C2_OK) {
            phase = PHASE_CLEAR_DATA;
        }
        break;
    }

    case PHASE_CLEAR_DATA:
        r = write_zero_chunk();
        if (r == I2C2_OK) {
            ++clear_idx;
            if (clear_idx >= OLED_CLEAR_TOTAL) {
                phase = PHASE_DISPLAY_ON;
            } else if (clear_idx % OLED_CLEAR_CHUNKS_PAGE == 0U) {
                phase = PHASE_CLEAR_POS;
            }
        }
        break;

    case PHASE_DISPLAY_ON: {
        const uint8_t pkt[2] = {OLED_CTRL_CMD, 0xAFU};
        r = i2c2_write(status.address, pkt, (uint8_t)sizeof(pkt));
        if (r == I2C2_OK) {
            memset(&shown, ' ', sizeof(shown));
            scan_idx = 0U;
            cur_page = cur_col = UINT8_MAX;
            status.ready = true;
            last_write_ms = now_ms;
            phase = PHASE_READY;
        }
        break;
    }

    case PHASE_READY:
        for (unsigned n = 0U; n < OLED_CELLS; ++n) {
            const uint8_t y = (uint8_t)(scan_idx / OLED_COLS);
            const uint8_t x = (uint8_t)(scan_idx % OLED_COLS);
            const char ch = screen->cell[y][x];
            if (shown.cell[y][x] != ch) {
                const uint8_t target_col = (uint8_t)(OLED_LEFT_MARGIN_PX + x * OLED_CHAR_STEP_PX);
                last_write_ms = now_ms;
                if (cur_page != y || cur_col != target_col) {
                    r = set_cursor(y, target_col);
                } else {
                    r = write_char_cell(ch);
                    if (r == I2C2_OK) {
                        shown.cell[y][x] = ch;
                        scan_idx = (scan_idx + 1U) % OLED_CELLS;
                    }
                }
                break;
            }
            scan_idx = (scan_idx + 1U) % OLED_CELLS;
        }
        /* Phát hiện rút màn hình định kỳ ngay cả khi nội dung không đổi. */
        if (r == I2C2_OK && (uint32_t)(now_ms - last_write_ms) >= OLED_CHECK_MS) {
            last_write_ms = now_ms;
            r = i2c2_write(status.address, NULL, 0U);
        }
        break;

    default:
        r = I2C2_INVALID;
        break;
    }

    if (r != I2C2_OK) {
        status.last_error = r;
        ++status.errors;
        status.ready = false;
        status.address = 0U;
        phase = PHASE_PROBE;
        probe_idx = 0U;
        cur_page = cur_col = UINT8_MAX;
        schedule_wait(now_ms, OLED_RETRY_MS);
    }
}
