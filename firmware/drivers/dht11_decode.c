/* Dùng chung cho test PC, non-RTOS và RTOS, không phụ thuộc thanh ghi. */
#include "dht11_decode.h"
#include <stddef.h>

/* SỬA: các cửa sổ đo giữa hai cạnh xuống cần đối chiếu trên PCB. */
#define BIT_COUNT       40U
#define RESPONSE_MIN_US 140U
#define RESPONSE_MAX_US 180U
#define BIT0_MIN_US      65U
#define BIT0_MAX_US      90U
#define BIT1_MIN_US     105U
#define BIT1_MAX_US     135U
#define HUMIDITY_MIN_PCT 20U
#define HUMIDITY_MAX_PCT 90U
#define TEMP_MAX_C       50U

dht11_status_t dht11_decode_capture(const uint16_t *edges, unsigned count,
                           uint8_t *temp_c, uint8_t *humidity_pct)
{
    /* Kiểm tra các con trỏ và số cạnh trước khi đọc. */
    if (edges == NULL || temp_c == NULL || humidity_pct == NULL || temp_c == humidity_pct) {
        return DHT11_INVALID_ARG;
    }
    if (count != DHT11_EDGE_COUNT) {
        return DHT11_BAD_COUNT;
    }

    /* Kiểm tra khoảng phản hồi, tính hiệu theo modulo 16 bit. */
    uint16_t response_us = (uint16_t)(edges[1] - edges[0]);
    if (response_us < RESPONSE_MIN_US || response_us > RESPONSE_MAX_US) {
        return DHT11_BAD_PULSE;
    }

    /* Giải mã 40 khoảng vào 5 byte cục bộ, MSB trước. */
    uint8_t data[5] = {0};
    for (unsigned i = 0U; i < BIT_COUNT; ++i) {
        uint16_t pulse_us = (uint16_t)(edges[i + 2U] - edges[i + 1U]);

        data[i / 8U] <<= 1U; /* Dịch trái để chừa chỗ cho bit mới (MSB trước) */

        if (pulse_us >= BIT0_MIN_US && pulse_us <= BIT0_MAX_US) {
            /* Bit 0: không cần set bit */
        } else if (pulse_us >= BIT1_MIN_US && pulse_us <= BIT1_MAX_US) {
            data[i / 8U] |= 1U;
        } else {
            /* Xung nằm ngoài cả hai cửa sổ (ví dụ 98 us) -> mơ hồ, từ chối */
            return DHT11_BAD_PULSE;
        }
    }

    /* Xác minh checksum rồi mới ghi cả hai đầu ra. */
    uint8_t checksum = (uint8_t)(data[0] + data[1] + data[2] + data[3]);
    if (checksum != data[4]) {
        return DHT11_CHECKSUM;
    }

    /* SỬA: khung toàn 0 vẫn đúng checksum. Lọc sơ bộ phần nguyên
     * theo dải dự kiến của module, chưa hiệu chuẩn theo nhiệt độ. */
    if (data[0] < HUMIDITY_MIN_PCT || data[0] > HUMIDITY_MAX_PCT ||
        data[2] > TEMP_MAX_C) {
        return DHT11_OUT_OF_RANGE;
    }

    *humidity_pct = data[0];
    *temp_c = data[2];
    return DHT11_OK;
}
