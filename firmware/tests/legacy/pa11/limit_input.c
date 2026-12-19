/** @file limit_input.c
 * @brief Chống dội hai chiều, không dùng mẫu đầu tiên làm mốc homing.
 */
#include "limit_input.h"
#include <stddef.h>

#define LIMIT_DEBOUNCE_MS       20U
#define LIMIT_MAX_SAMPLE_GAP_MS 10U

bool limit_input_init(limit_input_t *ctx, bool raw_active, uint32_t now_ms)
{
    if (ctx == NULL) {
        return false;
    }
    ctx->candidate_active = raw_active;
    ctx->candidate_since_ms = now_ms;
    ctx->last_sample_ms = now_ms;
    ctx->state = LIMIT_UNKNOWN;
    ctx->initialized = true;
    return true;
}

limit_state_t limit_input_update(limit_input_t *ctx, bool raw_active, uint32_t now_ms)
{
    if (ctx == NULL || !ctx->initialized) {
        return LIMIT_INVALID;
    }

    const uint32_t gap_ms = now_ms - ctx->last_sample_ms;
    ctx->last_sample_ms = now_ms;

    /* Mất dấu hoặc đổi mức: bỏ xác nhận cũ ngay, kể cả khi đang nhả. */
    if (gap_ms > LIMIT_MAX_SAMPLE_GAP_MS || raw_active != ctx->candidate_active) {
        ctx->candidate_active = raw_active;
        ctx->candidate_since_ms = now_ms;
        ctx->state = LIMIT_UNKNOWN;
    } else if (ctx->state == LIMIT_UNKNOWN &&
               (uint32_t)(now_ms - ctx->candidate_since_ms) >= LIMIT_DEBOUNCE_MS) {
        ctx->state = raw_active ? LIMIT_ACTIVE : LIMIT_RELEASED;
    }
    return ctx->state;
}

bool limit_input_blocks_down(const limit_input_t *ctx, bool raw_active, uint32_t now_ms)
{
    /* Chỉ cho phép sau khi đã xác nhận nhả và dữ liệu còn mới. */
    return raw_active || ctx == NULL || !ctx->initialized ||
           ctx->state != LIMIT_RELEASED ||
           (uint32_t)(now_ms - ctx->last_sample_ms) > LIMIT_MAX_SAMPLE_GAP_MS;
}
