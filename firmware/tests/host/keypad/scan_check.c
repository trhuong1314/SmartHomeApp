/* Thử K1 trên PC với thanh ghi giả, dùng định nghĩa bit của CMSIS thật. */
#include <assert.h>
#include <stdio.h>
#include "stm32f103xb.h"
static GPIO_TypeDef port;
static RCC_TypeDef clocks;
#undef GPIOA
#undef RCC
#define GPIOA (&port)
#define RCC (&clocks)
#include "../../../drivers/keypad.c"

int main(void)
{
    static const char keys[] = "123A456B789C*0#D";
    static const uint32_t commands[] = {0x1000EU, 0x2000DU, 0x4000BU, 0x80007U};
    port.CRH = 0x12345678U;
    keypad_init();
    assert((clocks.APB2ENR & RCC_APB2ENR_IOPAEN) != 0U);
    assert(port.CRL == 0x88886666U && port.CRH == 0x12345678U);
    assert(!keypad_scan_step(NULL));
    uint16_t result = 0U;
    port.IDR = 0U;
    assert(!keypad_scan_step(&result));
    keypad_init(); /* Phải bỏ hàng dở của lượt trước. */
    for (uint32_t pattern = 0U; pattern < 65536UL; ++pattern) {
        result = 0xA55AU;
        for (unsigned row = 0U; row < 4U; ++row) {
            assert(port.BSRR == commands[row]);
            port.IDR = ~(((pattern >> (4U * row)) & 15U) << 4U);
            const bool done = keypad_scan_step(&result);
            assert(done == (row == 3U));
            if (!done) assert(result == 0xA55AU);
        }
        assert(result == pattern);
        char expected = '\0';
        for (unsigned bit = 0U; bit < 16U; ++bit) {
            if (pattern == (1U << bit)) expected = keys[bit];
        }
        assert(keypad_decode_frame(result) == expected);
    }
    puts("PASS: 65536 frames, row commands, decoding, NULL and reinit");
    return 0;
}
