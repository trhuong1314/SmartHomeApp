/* Giải mã các cạnh E do driver tạo, so với bộ nhớ hiển thị giả. */
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "display.h"

static uint32_t now;
static uint8_t memory[128], cursor;
static unsigned calls, commands, data_bytes, init;
static uint8_t address = 0x3FU;
static bool missing;
uint32_t timebase_now_ms(void) { return now; }

i2c2_result_t i2c2_write(uint8_t addr, const uint8_t *bytes, uint8_t len)
{
    ++calls;
    if (missing || addr != address) return I2C2_NACK;
    if (!len) {
        assert(!bytes);
        return I2C2_OK;
    }
    assert(len == 3U || len == 6U);
    for (unsigned i = 0; i < len; i += 3U) {
        assert((bytes[i] & 0x0EU) == 8U);
        assert(bytes[i + 1] == (bytes[i] | 4U));
        assert(bytes[i + 2] == bytes[i]);
    }
    const bool data = (bytes[0] & 1U) != 0U;
    const uint8_t b = (bytes[0] & 0xF0U) | (len == 6U ? bytes[3] >> 4 : 0U);
    if (init < 9U) {
        const uint8_t expected[] = {48,48,48,32,40,8,1,6,12};
        assert(!data && b == expected[init]);
        assert(len == (init < 4U ? 3U : 6U));
        ++init;
        if (b == 1U) memset(memory, ' ', sizeof memory);
    } else if (data) {
        assert(cursor < sizeof memory);
        memory[cursor++] = b;
        ++data_bytes;
    } else {
        assert(b & 0x80U);
        cursor = b & 0x7FU;
        ++commands;
    }
    return I2C2_OK;
}

static void run(const lcd_screen_t *s, unsigned ms)
{
    while (ms--) {
        const unsigned before = calls;
        lcd2004_poll(++now, s);
        assert(calls - before <= 1U);
    }
}
static void verify(const lcd_screen_t *s)
{
    const uint8_t offsets[] = {0,64};
    for (unsigned y = 0; y < LCD_ROWS; ++y)
        assert(!memcmp(memory + offsets[y], s->cell[y], LCD_COLS));
}

int main(void)
{
    lcd_screen_t screen;
    bt_status_t s = {.dht_valid=true,.lux_valid=true,.gas_valid=true,
        .temp=27,.humidity=100,.lux=65535,.gas_raw=4095,.lock="ON",
        .curtain="OPENED",.automatic=true,.position_known=true,.percent=100};
    display_render(&screen, &s);
    assert(LCD_ROWS == 2U && LCD_COLS == 16U);
    assert(!memcmp(screen.cell[0], "T: 27C   RH:100%", LCD_COLS));
    assert(!memcmp(screen.cell[1], "D:LCK F:OFF C:OP", LCD_COLS));
    now = UINT32_MAX - 30U;
    lcd2004_init(now);
    run(&screen, 54);
    assert(!calls);
    run(&screen, 220);
    assert(lcd2004_status().ready && lcd2004_status().address == 0x3FU);
    verify(&screen);
    const unsigned before = calls;
    run(&screen, 100);
    assert(calls == before);
    const unsigned old = data_bytes;
    s.temp++;
    display_render(&screen, &s);
    run(&screen, 5);
    assert(data_bytes == old + 1U);
    verify(&screen);
    s.alarm = true;
    s.gas_valid = s.position_known = s.lux_valid = false;
    s.curtain = "DISABLED";
    display_render(&screen, &s);
    assert(!memcmp(screen.cell[0], "!! GAS ALARM !! ", LCD_COLS));
    assert(!memcmp(screen.cell[1], "D:LCK F:ON  C:DS", LCD_COLS));
    missing = true;
    run(&screen, 1);
    assert(!lcd2004_status().ready && lcd2004_status().errors == 1U);
    unsigned stopped = calls;
    run(&screen, 1999);
    assert(stopped == calls);
    missing = false;
    address = 0x27U;
    init = 0;
    run(&screen, 200);
    assert(lcd2004_status().ready && lcd2004_status().address == address);
    verify(&screen);
    missing = true;
    run(&screen, 1001);
    assert(!lcd2004_status().ready && lcd2004_status().errors == 2U);
    puts("PASS: LCD 16x2 init, DDRAM, single-cell refresh, alarm, retry, tick wrap");
    return 0;
}
