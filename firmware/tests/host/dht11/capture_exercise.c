/* Kiểm tra đúng hàm dùng chung với firmware. */
#include <stdio.h>
#include <stdbool.h>
#include "dht11_decode.h"

/* Khung 37 00 19 00 50, đơn vị 1 tick = 1 µs. */
static const uint16_t reference[DHT11_EDGE_COUNT] = {
    0, 160, 238, 316, 436, 556, 634, 754, 874, 994, 1072, 1150, 1228, 1306, 1384, 1462, 1540, 1618, 1696, 1774, 1852, 1972, 2092, 2170, 2248, 2368, 2446, 2524, 2602, 2680, 2758, 2836, 2914, 2992, 3070, 3190, 3268, 3388, 3466, 3544, 3622, 3700
};

int main(void)
{
    uint16_t edges[DHT11_EDGE_COUNT];
    const dht11_status_t expected[] = {
        DHT11_OK, DHT11_OK, DHT11_BAD_COUNT, DHT11_BAD_PULSE,
        DHT11_CHECKSUM, DHT11_BAD_PULSE, DHT11_OUT_OF_RANGE,
        DHT11_INVALID_ARG, DHT11_INVALID_ARG, DHT11_INVALID_ARG,
        DHT11_BAD_COUNT, DHT11_INVALID_ARG, DHT11_OUT_OF_RANGE
    };
    unsigned failures = 0U;
    for (unsigned test = 0U; test < sizeof expected / sizeof expected[0]; ++test) {
        uint8_t t = 99U, h = 98U;
        unsigned count = DHT11_EDGE_COUNT;
        for (unsigned i = 0U; i < DHT11_EDGE_COUNT; ++i) {
            edges[i] = reference[i];
            if (test == 1U) edges[i] = (uint16_t)(edges[i] + 65000U);
            if (test == 3U && i >= 2U) edges[i] += 20U;
            if (test == 4U && i == 41U) edges[i] += 42U;
            if (test == 5U && i >= 1U) edges[i] += 80U;
            if (test == 6U && i >= 2U) edges[i] = 160U + (i - 1U) * 78U;
        }
        if (test == 2U) --count;
        if (test == 10U) ++count;
        if (test == 12U) {
            /* 55% và 51 °C, checksum đúng nhưng nhiệt độ vượt dải. */
            const uint8_t frame[] = {55, 0, 51, 0, 106};
            for (unsigned i = 0; i < 40U; ++i) {
                unsigned bit = frame[i / 8U] & (128U >> (i % 8U));
                edges[i + 2U] = edges[i + 1U] + (bit ? 120U : 78U);
            }
        }
        dht11_status_t result = dht11_decode_capture(test == 7U ? NULL : edges,
            count, test == 8U ? NULL : &t, test == 9U ? NULL : (test == 11U ? &t : &h));
        bool pass = result == expected[test] && (result == DHT11_OK
                    ? (t == 25U && h == 55U) : (t == 99U && h == 98U));
        printf("%u %s (status=%d)\n", test, pass ? "PASS" : "FAIL", (int)result);
        if (!pass) ++failures;
    }
    return failures ? 1 : 0;
}
