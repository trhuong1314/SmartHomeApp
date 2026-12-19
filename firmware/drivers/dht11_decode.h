#ifndef DRIVERS_DHT11_DECODE_H_
#define DRIVERS_DHT11_DECODE_H_

#include <stdint.h>

#define DHT11_EDGE_COUNT 42U

typedef enum {
    DHT11_OK = 0, DHT11_BUSY, DHT11_NOT_READY, DHT11_INVALID_ARG,
    DHT11_TIMEOUT, DHT11_OVERCAPTURE, DHT11_BAD_COUNT, DHT11_BAD_PULSE,
    DHT11_CHECKSUM, DHT11_OUT_OF_RANGE
} dht11_status_t;

/** @brief Giải mã 42 cạnh xuống, 1 tick = 1 µs, dưới một vòng giữa hai cạnh.
 * @return DHT11_OK nếu hợp lệ. Khi lỗi giữ nguyên hai đầu ra khác địa chỉ.
 * @note Chỉ trả phần nguyên. Bên gọi phải loại khung bị overcapture/timeout.
 */
dht11_status_t dht11_decode_capture(const uint16_t *edges, unsigned count,
                                    uint8_t *temp_c, uint8_t *humidity_pct);

#endif
