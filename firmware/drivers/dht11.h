/*
 * dht11.h
 *
 *  Created on: 9 thg 12, 2026
 *      Author: truong
 */

#ifndef DRIVERS_DHT11_H_
#define DRIVERS_DHT11_H_

#include <stdint.h>
#include <stdbool.h>

/** @brief PB0 open-drain, cần kéo lên ngoài. Khởi tạo tick ms và DWT trước. */
void dht11_init (void);

/** @brief SỬA: trả phần nguyên bằng uint8_t, khớp biến nhận trong main.
 * @note Polling, chỉ gọi khi tick ms đang chạy và DWT init thành công.
 * @return false khi NULL, timeout hoặc checksum sai; không ghi output khi lỗi.
 */
bool dht11_read (uint8_t *out_temp, uint8_t *out_humi);

#endif /* DRIVERS_DHT11_H_ */
