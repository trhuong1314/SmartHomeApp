/** @file bt_protocol.c
 * @brief Parser dùng chung trên PC, bare-metal và RTOS.
 */
#include "bt_protocol.h"
#include <string.h>

static const char *const names[BT_COUNT] = {
    [BT_BAD] = "FRAME:INVALID", [BT_STATUS] = "STATUS:GET",
    [BT_LOCK_CLOSE] = "LOCK:CLOSE", [BT_LOCK_OPEN] = "LOCK:OPEN",
    [BT_FAN_ON] = "FAN:ON", [BT_FAN_OFF] = "FAN:OFF",
    [BT_ALARM_OFF] = "GAS:ALARM:OFF", [BT_ESTOP] = "ESTOP",
    [BT_CAL] = "CURTAIN:CAL",
    [BT_SET_CLOSED] = "CURTAIN:SETCLOSED", [BT_SET_OPEN] = "CURTAIN:SETOPEN",
    [BT_JOG_UP] = "CURTAIN:JOGUP", [BT_JOG_DOWN] = "CURTAIN:JOGDOWN",
    [BT_OPEN] = "CURTAIN:OPEN",
    [BT_CLOSE] = "CURTAIN:CLOSE", [BT_STOP] = "CURTAIN:STOP",
    [BT_AUTO] = "CURTAIN:AUTO", [BT_MANUAL] = "CURTAIN:MANUAL"
};

void bt_desync(bt_parser_t *p)
{
    *p = (bt_parser_t){.discard = true};
}

void bt_expire(bt_parser_t *p, uint32_t now)
{
    if ((p->used || p->cr) && now - p->last_ms >= BT_TIMEOUT_MS) {
        bt_desync(p);
    }
}

bt_command_t bt_feed(bt_parser_t *p, uint8_t byte, uint32_t now)
{
    bt_expire(p, now);
    p->last_ms = now;
    if (byte == '\n') {
        bt_command_t cmd = BT_BAD;
        if (!p->discard) {
            p->line[p->used] = '\0';
            if (!p->used) cmd = BT_NONE;
            for (unsigned i = BT_STATUS; i < BT_COUNT; ++i) {
                if (!strcmp(p->line, names[i])) {
                    cmd = (bt_command_t)i;
                    break;
                }
            }
        }
        *p = (bt_parser_t){0};
        return cmd;
    }
    if (p->discard) return BT_NONE;
    if (p->cr) bt_desync(p);
    else if (byte == '\r') p->cr = true;
    else if (byte < 32U || byte > 126U || p->used == BT_LINE_MAX) bt_desync(p);
    else p->line[p->used++] = (char)byte;
    return BT_NONE;
}

/* Giữ chỗ cho LF. Nếu quá dài, loại toàn bộ thay vì gửi nửa khung. */
static void append(bt_frame_t *f, const char *text)
{
    while (*text && f->len < BT_FRAME_SIZE) f->bytes[f->len++] = *text++;
}

static void number(bt_frame_t *f, const char *key, uint16_t value)
{
    char buf[6];
    unsigned i = sizeof buf - 1U;
    buf[i] = '\0';
    do {
        buf[--i] = (char)('0' + value % 10U);
        value /= 10U;
    } while (value);
    append(f, key);
    append(f, &buf[i]);
}

static void end_line(bt_frame_t *f)
{
    if (f->len >= BT_FRAME_SIZE) f->len = 0U;
    else f->bytes[f->len++] = '\n';
}

void bt_reply(bt_frame_t *f, bt_command_t cmd, const char *error)
{
    f->len = 0U;
    append(f, error ? "NACK:" : "ACK:");
    append(f, names[cmd > BT_NONE && cmd < BT_COUNT ? cmd : BT_BAD]);
    if (error) {
        append(f, ":");
        append(f, error);
    }
    end_line(f);
}

void bt_status_frame(bt_frame_t *f, const bt_status_t *s)
{
    f->len = 0U;
    append(f, "STATUS");
    if (s->dht_valid) {
        number(f, ":T=", s->temp);
        number(f, ":H=", s->humidity);
    }
    if (s->lux_valid) number(f, ":LUX=", s->lux);
    if (s->gas_valid) number(f, ":RAW=", s->gas_raw);
    append(f, s->alarm ? ":ALARM=ON:FAN=ON" : ":ALARM=OFF:FAN=OFF");
    append(f, ":LOCK=");
    append(f, s->lock ? s->lock : "FAULT");
    append(f, ":STATE=");
    append(f, s->curtain ? s->curtain : "FAULT");
    if (s->position_known) number(f, ":CUR=", s->percent);
    append(f, s->automatic ? ":MODE=AUTO" : ":MODE=MANUAL");
    end_line(f);
}

void bt_alert(bt_frame_t *f)
{
    f->len = 0U;
    append(f, "EVENT:GAS:ALERT");
    end_line(f);
}
