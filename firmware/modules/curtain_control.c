/** @file curtain_control.c
 * @brief Điều khiển theo số lần đổi pha, không có phản hồi vị trí cơ khí.
 */
#include "curtain_control.h"
#include "stepper_tim.h"

#define LIGHT_STABLE_MS 3000U
#define MAX_LIGHT_GAP_MS 100U
#define MAX_TRAVEL_MS 120000U
#define STALL_MS 200U

bool curtain_init(curtain_t *c, const curtain_config_t *cfg)
{
    if (!c) return false;
    *c = (curtain_t){.state = CURTAIN_DISABLED, .error = CURTAIN_CONFIG};
    if (!cfg || !cfg->jog_steps || cfg->jog_steps > cfg->travel ||
        cfg->dark_lux >= cfg->bright_lux || cfg->period_us < 2U ||
        cfg->period_us > UINT16_MAX + 1U ||
        ((uint64_t)cfg->travel + 1U) * cfg->period_us >= MAX_TRAVEL_MS * 1000U ||
        stepper_snapshot().state != STEP_IDLE) return false;
    c->config = *cfg;
    c->state = CURTAIN_UNSET;
    c->error = CURTAIN_OK;
    return true;
}

static void manual(curtain_t *c)
{
    c->automatic = false;
    c->candidate = CURTAIN_NONE;
}

static bool fault(curtain_t *c, curtain_error_t reason)
{
    stepper_stop();
    manual(c);
    c->position_known = false;
    c->state = CURTAIN_FAULT;
    c->error = reason;
    return false;
}

static void stopped(curtain_t *c)
{
    if (!c->position_known) c->state = CURTAIN_UNSET;
    else if (!c->position) c->state = CURTAIN_CLOSED;
    else if (c->position == c->config.travel) c->state = CURTAIN_OPENED;
    else c->state = CURTAIN_PAUSED;
}

static bool start(curtain_t *c, bool up, uint32_t now)
{
    /* Chỉ nhích khi chưa đặt mốc. Lệnh thường chỉ đi đoạn còn thiếu. */
    const uint32_t count = !c->position_known ? c->config.jog_steps :
                           up ? c->config.travel - c->position : c->position;
    if (!count) return true;
    if (!stepper_start(up ? STEP_UP : STEP_DOWN, count)) return fault(c, CURTAIN_DRIVER);
    c->state = !c->position_known ? CURTAIN_JOGGING :
               up ? CURTAIN_OPENING : CURTAIN_CLOSING;
    c->last_remaining = count;
    c->started_ms = c->last_progress_ms = now;
    c->candidate = CURTAIN_NONE;
    return true;
}

static bool progress(curtain_t *c, uint32_t now, bool stop)
{
    /* Khóa TIM2 trước khi chụp để tính đủ cả bước cuối sát lệnh STOP. */
    if (stop) stepper_stop();
    const step_snapshot_t m = stepper_snapshot();
    if (m.remaining > c->last_remaining) return fault(c, CURTAIN_DRIVER);
    if (m.remaining != c->last_remaining) {
        c->last_progress_ms = now;
        c->last_remaining = m.remaining;
    }
    if (c->position_known) {
        c->position = c->state == CURTAIN_OPENING ?
                      c->config.travel - m.remaining : m.remaining;
    }
    if ((m.state == STEP_DONE && !m.remaining) || (stop && m.state == STEP_STOPPED)) {
        stopped(c);
        return true;
    }
    if (m.state != STEP_RUNNING || stop) return fault(c, CURTAIN_DRIVER);
    if (now - c->last_progress_ms >= STALL_MS || now - c->started_ms >= MAX_TRAVEL_MS)
        return fault(c, CURTAIN_TIMEOUT);
    return true;
}

static bool automatic_move(curtain_t *c, curtain_input_t in)
{
    curtain_command_t want = CURTAIN_NONE;
    if (in.lux_valid) {
        if (c->position < c->config.travel && in.lux >= c->config.bright_lux)
            want = CURTAIN_OPEN;
        if (c->position && in.lux <= c->config.dark_lux) want = CURTAIN_CLOSE;
    }
    if (want != c->candidate || in.now_ms - c->last_poll_ms > MAX_LIGHT_GAP_MS) {
        c->candidate = want;
        c->light_since_ms = in.now_ms;
    }
    c->last_poll_ms = in.now_ms;
    if (want == CURTAIN_NONE || in.now_ms - c->light_since_ms < LIGHT_STABLE_MS)
        return true;
    return start(c, want == CURTAIN_OPEN, in.now_ms);
}

bool curtain_update(curtain_t *c, curtain_input_t in, curtain_command_t cmd)
{
    if (!c || c->state == CURTAIN_DISABLED) return false;
    if (cmd == CURTAIN_STOP || cmd == CURTAIN_MANUAL) manual(c);
    if (c->state == CURTAIN_OPENING || c->state == CURTAIN_CLOSING ||
        c->state == CURTAIN_JOGGING) {
        const bool ok = progress(c, in.now_ms, cmd == CURTAIN_STOP);
        return ok && (cmd == CURTAIN_NONE || cmd == CURTAIN_STOP || cmd == CURTAIN_MANUAL);
    }
    if (cmd == CURTAIN_STOP || cmd == CURTAIN_MANUAL) return true;
    if (cmd == CURTAIN_CAL) {
        manual(c);
        c->position_known = false;
        c->state = CURTAIN_UNSET;
        c->error = CURTAIN_OK;
        return true;
    }
    if (c->state == CURTAIN_UNSET) {
        if (cmd == CURTAIN_JOG_UP || cmd == CURTAIN_JOG_DOWN)
            return start(c, cmd == CURTAIN_JOG_UP, in.now_ms);
        if (cmd != CURTAIN_SET_CLOSED && cmd != CURTAIN_SET_OPEN) return cmd == CURTAIN_NONE;
        c->position = cmd == CURTAIN_SET_OPEN ? c->config.travel : 0U;
        c->position_known = true;
        stopped(c);
        return true;
    }
    if (!c->position_known) return false;
    if (cmd == CURTAIN_OPEN || cmd == CURTAIN_CLOSE) {
        manual(c);
        return start(c, cmd == CURTAIN_OPEN, in.now_ms);
    }
    if (cmd == CURTAIN_AUTO) c->automatic = true;
    else if (cmd != CURTAIN_NONE) return false;
    return !c->automatic || automatic_move(c, in);
}
