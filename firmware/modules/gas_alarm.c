/** @file gas_alarm.c
 * @brief Cài đặt module cảnh báo gas.
 */

#include "gas_alarm.h"
#include <stddef.h>

#define GAS_ADC_MAX_RAW 4095U

static bool config_valid(const gas_config_t *cfg)
{
    if (cfg == NULL) {
        return false;
    }
    /* 0 <= low < high <= 4095 */
    if (cfg->low_raw >= cfg->high_raw) {
        return false;
    }
    if (cfg->high_raw > GAS_ADC_MAX_RAW) {
        return false;
    }
    /* Các khoảng thời gian xác nhận và hạn mẫu phải dương */
    if (cfg->trigger_ms == 0U || cfg->clear_ms == 0U || cfg->max_gap_ms == 0U) {
        return false;
    }
    return true;
}

bool gas_alarm_init_config(gas_alarm_t *ctx, const gas_config_t *cfg, uint32_t now_ms)
{
    if (ctx == NULL) {
        return false;
    }

    if (!config_valid(cfg)) {
        /* Init lại thất bại: bỏ toàn bộ cấu hình và dữ liệu của phiên cũ. */
        *ctx = (gas_alarm_t){ .sensor_state = GAS_SENSOR_FAULT,
                              .current_state = GAS_STATE_INVALID };
        return false;
    }

    /* Sao chép trước khi thay context, kể cả khi cfg trỏ vào ctx->config. */
    const gas_config_t config = *cfg;
    *ctx = (gas_alarm_t){
        .config = config,
        .sensor_state = config.warmup_ms ? GAS_SENSOR_WARMUP : GAS_SENSOR_WAIT_SAMPLE,
        .current_state = GAS_STATE_NORMAL,
        .warmup_start_ms = now_ms,
        .warmup_pending = config.warmup_ms != 0U,
        .state_change_ms = now_ms,
        .initialized = true
    };
    return true;
}

static gas_status_t make_status(const gas_alarm_t *ctx)
{
    return (gas_status_t){
        .sensor_state = ctx->sensor_state,
        .alarm_state = ctx->current_state,
        .sample_valid = ctx->has_sample && ctx->sensor_state == GAS_SENSOR_READY
    };
}

/* SỬA: mất dữ liệu hủy cả hai quá trình xác nhận, giữ báo động đã chốt. */
static void measurement_fault(gas_alarm_t *ctx)
{
    ctx->sensor_state = GAS_SENSOR_FAULT;
    ctx->has_sample = false;
    if (ctx->current_state == GAS_STATE_WARNING) {
        ctx->current_state = GAS_STATE_NORMAL;
    } else if (ctx->current_state == GAS_STATE_CLEAR_PENDING) {
        ctx->current_state = GAS_STATE_ALARM;
    }
}

gas_status_t gas_alarm_step(gas_alarm_t *ctx, gas_event_t event,
                            uint16_t raw, uint32_t now_ms)
{
    if (ctx == NULL || !ctx->initialized) {
        return (gas_status_t){ .sensor_state = GAS_SENSOR_FAULT,
                               .alarm_state = GAS_STATE_INVALID };
    }

    /* Chỉ SAMPLE mang dữ liệu. Không coi sự kiện lạ là mẫu ADC. */
    if ((event != GAS_TICK && event != GAS_SAMPLE) ||
        (event == GAS_SAMPLE && raw > GAS_ADC_MAX_RAW)) {
        measurement_fault(ctx);
        return make_status(ctx);
    }

    /* SỬA: lỗi ADC không làm bộ sưởi ổn định sớm hơn. */
    if (ctx->warmup_pending) {
        if ((uint32_t)(now_ms - ctx->warmup_start_ms) < ctx->config.warmup_ms) {
            if (event == GAS_SAMPLE) {
                ctx->sensor_state = GAS_SENSOR_WARMUP;
            }
            return make_status(ctx);
        }
        ctx->warmup_pending = false;
        if (ctx->sensor_state == GAS_SENSOR_WARMUP) {
            ctx->sensor_state = GAS_SENSOR_WAIT_SAMPLE;
        }
    }

    /* SỬA: tính hạn mẫu đầu từ lúc hết warmup, kể cả khi main gọi muộn.
     * Kiểm tra mốc cũ trước khi nhận mẫu. Đúng max_gap_ms đã hết hạn. */
    const uint32_t anchor = ctx->has_sample ? ctx->last_sample_ms
        : ctx->warmup_start_ms + ctx->config.warmup_ms;
    if (ctx->sensor_state != GAS_SENSOR_FAULT &&
        (uint32_t)(now_ms - anchor) >= ctx->config.max_gap_ms) {
        measurement_fault(ctx);
    }
    if (event == GAS_TICK) {
        return make_status(ctx);
    }

    /* Mẫu phục hồi cũng đi qua FSM. Không ép ALARM về NORMAL hay WARNING. */
    ctx->sensor_state = GAS_SENSOR_READY;
    ctx->last_sample_ms = now_ms;
    ctx->has_sample = true;

    switch (ctx->current_state) {
    case GAS_STATE_NORMAL:
        if (raw >= ctx->config.high_raw) {
            ctx->current_state = GAS_STATE_WARNING;
            ctx->state_change_ms = now_ms;
        }
        break;

    case GAS_STATE_WARNING:
        if (raw >= ctx->config.high_raw) {
            if ((uint32_t)(now_ms - ctx->state_change_ms) >= ctx->config.trigger_ms) {
                ctx->current_state = GAS_STATE_ALARM;
                ctx->state_change_ms = now_ms;
            }
        } else {
            ctx->current_state = GAS_STATE_NORMAL;
            ctx->state_change_ms = now_ms;
        }
        break;

    case GAS_STATE_ALARM:
        if (raw <= ctx->config.low_raw) {
            ctx->current_state = GAS_STATE_CLEAR_PENDING;
            ctx->state_change_ms = now_ms;
        }
        break;

    case GAS_STATE_CLEAR_PENDING:
        if (raw <= ctx->config.low_raw) {
            if ((uint32_t)(now_ms - ctx->state_change_ms) >= ctx->config.clear_ms) {
                ctx->current_state = GAS_STATE_NORMAL;
                ctx->state_change_ms = now_ms;
            }
        } else {
            ctx->current_state = GAS_STATE_ALARM;
            ctx->state_change_ms = now_ms;
        }
        break;

    case GAS_STATE_INVALID:
    default:
        ctx->current_state = GAS_STATE_INVALID;
        break;
    }

    return make_status(ctx);
}
