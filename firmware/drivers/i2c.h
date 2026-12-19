/*
 * i2c.h
 *
 *  Created on: 9 thg 12, 2026
 *      Author: truong
 */

#ifndef DRIVERS_I2C_H_
#define DRIVERS_I2C_H_

#include <stdint.h>
#include <stdbool.h>

/** Gọi tuần tự sau khi tick 1 ms hoạt động, ngoài ISR. Địa chỉ 7 bit.
 * Timeout chung cho một giao dịch, phục hồi có thêm tối đa một ngân sách chờ.
 * Các hàm bool trả false khi lỗi. Bỏ toàn bộ dữ liệu đọc nếu thất bại. */
#define I2C_TIMEOUT_MS	10U

/** @brief SỬA: thống nhất i2c_init; API hiện cố định I2C1 PB6/PB7. */
void i2c_init (void);

/** @brief Ghi một byte vào thanh ghi của thiết bị. */
bool i2c_write (uint8_t slave_addr, uint8_t reg_addr, uint8_t data);

/** @brief Gửi một byte lệnh trực tiếp. */
bool i2c_send_command (uint8_t slave_addr, uint8_t cmd);

// SỬA: len dùng uint16_t giống định nghĩa; giao dịch hiện vẫn chặn.
/** @brief Đọc trực tiếp len byte, len bằng 0 thì bỏ qua. */
bool i2c_read_direct (uint8_t slave_addr, uint8_t *data, uint16_t len);

/** @brief Ghi địa chỉ thanh ghi rồi repeated START để đọc len byte. */
bool i2c_read (uint8_t slave_addr, uint8_t reg_addr, uint8_t *data, uint16_t len);

/* Ghi địa chỉ thanh ghi và tối đa 9 byte trong cùng giao dịch. */
bool i2c_write_register_bytes(uint8_t addr, uint8_t reg, const uint8_t *data, uint8_t len);

#endif /* DRIVERS_I2C_H_ */
