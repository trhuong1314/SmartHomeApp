/* Mô phỏng GDDRAM 128x64 của SSD1306 để kiểm tra driver OLED và display_render. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "display.h"

static uint32_t now;
static uint8_t gddram[8][128];
static uint8_t page, col;
static uint8_t address = 0x3DU;
static bool missing, display_on, charge_pump_on;
static unsigned calls, cmd_calls, data_calls;

uint32_t timebase_now_ms(void) { return now; }

i2c2_result_t i2c2_write(uint8_t addr, const uint8_t *bytes, uint8_t len)
{
    ++calls;
    if (missing || addr != address) return I2C2_NACK;
    if (len == 0U) {
        assert(bytes == NULL);
        return I2C2_OK;
    }
    assert(bytes != NULL && len <= 17U);
    if (bytes[0] == 0x00U) {
        ++cmd_calls;
        for (unsigned i = 1U; i < len; ++i) {
            const uint8_t c = bytes[i];
            if (c == 0xAEU) display_on = false;
            else if (c == 0xAFU) display_on = true;
            else if (c == 0x8DU && i + 1U < len) {
                if (bytes[i + 1U] == 0x14U) charge_pump_on = true;
                ++i;
            } else if ((c & 0xF8U) == 0xB0U) {
                page = c & 0x07U;
            } else if (c <= 0x0FU) {
                col = (uint8_t)((col & 0xF0U) | (c & 0x0FU));
            } else if ((c & 0xF0U) == 0x10U) {
                col = (uint8_t)((col & 0x0FU) | ((c & 0x0FU) << 4U));
            } else if (c == 0xD5U || c == 0xA8U || c == 0xD3U || c == 0x20U ||
                       c == 0xDAU || c == 0x81U || c == 0xD9U || c == 0xDBU) {
                ++i; /* Bỏ qua tham số của lệnh 2 byte. */
            }
        }
    } else if (bytes[0] == 0x40U) {
        ++data_calls;
        for (unsigned i = 1U; i < len; ++i) {
            assert(page < 8U && col < 128U);
            gddram[page][col++] = bytes[i];
        }
    } else {
        assert(0 && "Invalid SSD1306 control byte");
    }
    return I2C2_OK;
}

static void run(const oled_screen_t *s, unsigned ms)
{
    while (ms--) {
        const unsigned before = calls;
        oled_ssd1306_poll(++now, s);
        assert(calls - before <= 1U);
    }
}

static bool page_has_ink(uint8_t p)
{
    for (unsigned x = 0U; x < 128U; ++x) {
        if (gddram[p][x] != 0U) return true;
    }
    return false;
}

int main(void)
{
    oled_screen_t screen;
    bt_status_t s = {
        .dht_valid = true, .lux_valid = true, .gas_valid = true,
        .temp = 27U, .humidity = 65U, .lux = 350U, .gas_raw = 1200U,
        .lock = "ON", .curtain = "OPENED", .automatic = true,
        .position_known = true, .percent = 100U
    };
    display_render(&screen, &s);
    assert(OLED_ROWS == 8U && OLED_COLS == 21U);
    assert(!memcmp(screen.cell[0], "  SMART HOME STM32   ", OLED_COLS));
    assert(!memcmp(screen.cell[2], "T: 27C   RH: 65%     ", OLED_COLS));
    assert(!memcmp(screen.cell[3], "Lux :  350 lx        ", OLED_COLS));
    assert(!memcmp(screen.cell[4], "Gas : 1200  [OK]     ", OLED_COLS));
    assert(!memcmp(screen.cell[5], "Cua : KHOA           ", OLED_COLS));
    assert(!memcmp(screen.cell[6], "Rem : MO   100% AUTO ", OLED_COLS));
    assert(!memcmp(screen.cell[7], "Quat:TAT  Coi:TAT    ", OLED_COLS));

    memset(gddram, 0xFF, sizeof(gddram));
    now = UINT32_MAX - 30U; /* Kiểm tra đi qua biên tràn 32-bit. */
    oled_ssd1306_init(now);
    run(&screen, 54U);
    assert(calls == 0U);

    /* Probe 0x3C (NACK) -> 0x3D (ACK) -> 16 lệnh init -> 72 bước xóa -> Display ON -> vẽ hết ô khác ' '. */
    run(&screen, 400U);
    assert(oled_ssd1306_status().ready);
    assert(oled_ssd1306_status().address == 0x3DU);
    assert(display_on && charge_pump_on);
    for (uint8_t p = 0U; p < 8U; ++p) {
        assert(page_has_ink(p));
    }

    /* Khi nội dung không đổi, không gửi thêm giao dịch trong 100 ms. */
    const unsigned stable_calls = calls;
    run(&screen, 100U);
    assert(calls == stable_calls);

    /* Đổi đúng 1 chữ số nhiệt độ -> chỉ ghi đúng 1 gói dữ liệu ký tự. */
    const unsigned before_data = data_calls;
    s.temp = 28U;
    display_render(&screen, &s);
    run(&screen, 5U);
    assert(data_calls == before_data + 1U);

    /* Chuyển sang báo động gas. */
    s.alarm = true;
    s.gas_raw = 2150U;
    s.lock = "OFF";
    s.curtain = "UNSET";
    s.position_known = false;
    s.automatic = false;
    display_render(&screen, &s);
    assert(!memcmp(screen.cell[0], "   !! GAS ALARM !!   ", OLED_COLS));
    assert(!memcmp(screen.cell[1], "  COI:BAT  QUAT:BAT  ", OLED_COLS));
    assert(!memcmp(screen.cell[4], "Gas : 2150  [ALARM]  ", OLED_COLS));
    assert(!memcmp(screen.cell[5], "Cua : MO             ", OLED_COLS));
    assert(!memcmp(screen.cell[6], "Rem : CHUA ---% MAN  ", OLED_COLS));
    assert(!memcmp(screen.cell[7], "Quat:BAT  Coi:BAT    ", OLED_COLS));

    /* Giả lập rút màn hình -> phát hiện lỗi, chờ 2000 ms rồi dò lại ở 0x3C. */
    missing = true;
    run(&screen, 1U);
    assert(!oled_ssd1306_status().ready && oled_ssd1306_status().errors == 1U);
    const unsigned stopped = calls;
    run(&screen, 1999U);
    assert(calls == stopped);

    missing = false;
    address = 0x3CU;
    display_on = false;
    run(&screen, 400U);
    assert(oled_ssd1306_status().ready && oled_ssd1306_status().address == 0x3CU);
    assert(display_on);

    /* Mất màn hình khi nội dung tĩnh -> heartbeat sau 1000 ms phát hiện. */
    missing = true;
    run(&screen, 1001U);
    assert(!oled_ssd1306_status().ready && oled_ssd1306_status().errors == 2U);

    puts("PASS: OLED SSD1306 128x64 init, clear, 8x21 render, single-cell refresh, alarm, retry, tick wrap");
    return 0;
}
