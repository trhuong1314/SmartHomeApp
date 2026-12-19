/** @file curtain_control.h
 * @brief Rèm vòng hở. Vị trí chỉ là ước lượng từ mốc do người dùng xác nhận.
 */
#ifndef CURTAIN_CONTROL_H
#define CURTAIN_CONTROL_H
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    CURTAIN_NONE, CURTAIN_CAL, CURTAIN_OPEN, CURTAIN_CLOSE,
    CURTAIN_STOP, CURTAIN_AUTO, CURTAIN_MANUAL, CURTAIN_SET_CLOSED,
    CURTAIN_SET_OPEN, CURTAIN_JOG_UP, CURTAIN_JOG_DOWN
} curtain_command_t;

typedef enum {
    CURTAIN_DISABLED, CURTAIN_UNSET, CURTAIN_CLOSED, CURTAIN_OPENING,
    CURTAIN_OPENED, CURTAIN_CLOSING, CURTAIN_PAUSED, CURTAIN_FAULT,
    CURTAIN_JOGGING
} curtain_state_t;

typedef enum {
    CURTAIN_OK, CURTAIN_CONFIG, CURTAIN_DRIVER, CURTAIN_TIMEOUT
} curtain_error_t;

typedef struct {
    uint32_t travel, jog_steps; /* Đơn vị nửa bước. */
    uint16_t dark_lux, bright_lux;
    uint32_t period_us;
} curtain_config_t;

typedef struct {
    curtain_config_t config;
    curtain_state_t state;
    curtain_error_t error;
    uint32_t position, started_ms, light_since_ms, last_poll_ms;
    uint32_t last_progress_ms, last_remaining;
    bool position_known, automatic;
    curtain_command_t candidate;
} curtain_t;

typedef struct {
    uint32_t now_ms;
    bool lux_valid;
    uint16_t lux;
} curtain_input_t;

/** @brief Sau reset đợi người dùng đặt mốc, không tự chạy. */
bool curtain_init(curtain_t *ctx, const curtain_config_t *config);
/** @brief Phục vụ một lượt, trả false nếu lệnh bị từ chối hoặc có lỗi. */
bool curtain_update(curtain_t *ctx, curtain_input_t in, curtain_command_t command);
#endif
