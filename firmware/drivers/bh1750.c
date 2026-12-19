/*
 * bh1750.c
 *
 *  Created on: 10 thg 12, 2026
 *      Author: truong
 */

#include "bh1750.h"
#include "i2c.h"
#include "clock_ms.h"

#define BH1750_ADDR     0x23    // ADDR nối GND
#define BH1750_CMD_ONE_TIME_H   0x20U
#define BH1750_MEASURE_TIME_MS  180U    // Thời gian đo tối đa

typedef enum {
    BH1750_STATE_IDLE = 0,
    BH1750_STATE_MEASURE
} bh1750_state_t;

static bh1750_state_t state = BH1750_STATE_IDLE;
static uint32_t measure_start_ms = 0;

void bh1750_init (void)
{
    state = BH1750_STATE_IDLE;
}

bh1750_status_t bh1750_start_measure(void)
{
    if (state != BH1750_STATE_IDLE) return BH1750_BUSY;

    // Gửi lệnh
    if (!i2c_send_command(BH1750_ADDR, BH1750_CMD_ONE_TIME_H)) return BH1750_ERROR;

    state = BH1750_STATE_MEASURE;
    /* SỬA: tính từ sau STOP thành công, tránh tính cả thời gian gửi. */
    measure_start_ms = timebase_now_ms();
    return BH1750_OK;
}

bh1750_status_t bh1750_try_read (uint32_t now_ms, uint16_t *out_lux)
{
    if (out_lux == 0) return BH1750_ERROR;

    if (state != BH1750_STATE_MEASURE) return BH1750_NOT_READY;

    /* SỬA: tick 1 ms làm tròn xuống. Đợi qua 180 tick để bảo đảm
     * đủ 180 ms thực, kể cả khi lệnh kết thúc ngay trước tick kế. */
    if ((uint32_t)(now_ms - measure_start_ms) <= BH1750_MEASURE_TIME_MS) {
        return BH1750_BUSY;
    }

    uint8_t buf[2];
    if (!i2c_read_direct(BH1750_ADDR, buf, 2)) {
        state = BH1750_STATE_IDLE;
        return BH1750_ERROR;
    }

    uint16_t raw = ((uint16_t)buf[0] << 8) | buf[1];
    *out_lux = (uint16_t)(((uint32_t)raw * 5U) / 6U);

    state = BH1750_STATE_IDLE;
    return BH1750_OK;
}
