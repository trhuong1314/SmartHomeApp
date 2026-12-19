/*
 * bh1750.h
 *
 *  Created on: 10 thg 12, 2026
 *      Author: truong
 */

#ifndef DRIVERS_BH1750_H_
#define DRIVERS_BH1750_H_

#include <stdint.h>
#include <stdbool.h>

typedef enum {
	BH1750_OK = 0,
	BH1750_BUSY,
	BH1750_NOT_READY,
	BH1750_ERROR
} bh1750_status_t;

/** @brief Đặt cảm biến về trạng thái rảnh sau khi ứng dụng khởi tạo I2C1. */
void bh1750_init (void);

/** @brief Gửi lệnh, tự lấy mốc tick 1 ms ngay sau khi gửi xong.
 * @return OK nếu đã gửi, BUSY nếu đang đo, ERROR nếu giao dịch lỗi. */
bh1750_status_t bh1750_start_measure(void);

/** @brief Dùng tick mới từ timebase_now_ms(), cùng nguồn với lúc gửi.
 * @return NOT_READY khi rảnh, BUSY khi chưa qua 180 tick, ERROR khi lỗi.
 * Chỉ ghi out_lux khi OK. Một vòng chính hoặc task sở hữu phép đo. */
bh1750_status_t bh1750_try_read (uint32_t now_ms, uint16_t *out_lux);

#endif /* DRIVERS_BH1750_H_ */
