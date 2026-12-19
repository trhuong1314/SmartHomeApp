/** @file i2c2.h
 * @brief Master ghi cho LCD trên CN9. Một nơi sở hữu bus.
 */
#ifndef DRIVERS_I2C2_H
#define DRIVERS_I2C2_H
#include <stdint.h>
typedef enum {
    I2C2_OK, I2C2_INVALID, I2C2_BUSY, I2C2_TIMEOUT, I2C2_NACK,
    I2C2_BUS_ERROR, I2C2_LOST
} i2c2_result_t;
/** @brief Cấu hình PB10/PB11 và Standard Mode 100 kHz. */
i2c2_result_t i2c2_init(uint32_t pclk_hz);
/** @brief Ghi một giao dịch, len=0 chỉ kiểm tra ACK địa chỉ 7 bit. */
i2c2_result_t i2c2_write(uint8_t addr, const uint8_t *data, uint8_t len);
#endif
