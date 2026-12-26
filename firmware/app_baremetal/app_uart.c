/** @file app_uart.c
 * @brief USART1 dành riêng cho Bluetooth. Không ghi log vào luồng lệnh.
 */
#include "app.h"
#include "clock_ms.h"
#include "usart.h"
#include <stddef.h>

#define BT_BAUD 9600U
#define BYTE_BUDGET 16U
#define QUEUE_SIZE 3U
#define STATUS_PERIOD_MS 1000U
#define TX_STALL_MS 300U

static bool enabled, last_alarm, alert_pending, resync_tx;
static bt_parser_t parser;
static bt_frame_t queue[QUEUE_SIZE];
static unsigned head, count, offset;
static uint32_t last_status_ms, last_progress_ms;
static volatile uint32_t rx_errors, tx_dropped, tx_stalls;
static volatile usart_stats_t obs_stats;

void app_uart_init(uint32_t pclk2_hz)
{
    enabled = usart1_init(pclk2_hz, BT_BAUD) == USART_OK;
    last_status_ms = timebase_now_ms();
}

static bt_frame_t *reserve(uint32_t now)
{
    if (count == QUEUE_SIZE) {
        ++tx_dropped;
        return NULL;
    }
    if (!count) last_progress_ms = now;
    bt_frame_t *slot = &queue[(head + count) % QUEUE_SIZE];
    ++count;
    return slot;
}

static void send_status(uint32_t now)
{
    bt_frame_t *slot = reserve(now);
    if (!slot) return;
    bt_status_t s = {.lock = app_door_status()};
    app_environment_status(&s, now);
    app_gas_status(&s, now);
    app_curtain_status(&s);
    bt_status_frame(slot, &s);
    last_status_ms = now;
}

static void dispatch(bt_command_t cmd, uint32_t now)
{
    static const curtain_command_t actions[BT_COUNT] = {
        [BT_CAL] = CURTAIN_CAL, [BT_SET_CLOSED] = CURTAIN_SET_CLOSED,
        [BT_SET_OPEN] = CURTAIN_SET_OPEN, [BT_JOG_UP] = CURTAIN_JOG_UP,
        [BT_JOG_DOWN] = CURTAIN_JOG_DOWN,
        [BT_OPEN] = CURTAIN_OPEN,
        [BT_CLOSE] = CURTAIN_CLOSE, [BT_STOP] = CURTAIN_STOP,
        [BT_AUTO] = CURTAIN_AUTO, [BT_MANUAL] = CURTAIN_MANUAL
    };
    if (cmd == BT_STATUS) {
        send_status(now);
        return;
    }
    bt_frame_t *slot = reserve(now);
    /* Khi nghẽn, vẫn cho dừng rèm. Không khởi động lệnh nếu mất phản hồi. */
    if (!slot && cmd != BT_STOP && cmd != BT_ESTOP) return;
    const char *error = NULL;
    switch (cmd) {
    case BT_LOCK_OPEN:
        if (!app_door_open()) error = "ERR04";
        break;
    case BT_LOCK_CLOSE:
        if (!app_door_close()) error = "ERR04";
        break;
    case BT_ESTOP:
        /* Chỉ dừng chuyển động rèm, không vô hiệu hóa báo gas. */
        (void)app_curtain_execute(CURTAIN_STOP);
        break;
    case BT_FAN_ON: case BT_FAN_OFF: case BT_ALARM_OFF:
        error = "ERR07";
        break;
    case BT_BAD:
        error = "ERR05";
        break;
    default:
        if (!app_curtain_execute(actions[cmd])) error = "ERR08";
        break;
    }
    if (slot) bt_reply(slot, cmd, error);
}

static void transmit(uint32_t now)
{
    if (count && now - last_progress_ms >= TX_STALL_MS) {
        ++tx_stalls;
        tx_dropped += count;
        count = offset = 0U;
        resync_tx = true;
    }
    for (unsigned i = 0; i < BYTE_BUDGET && (count || resync_tx); ++i) {
        bt_frame_t *frame = &queue[head];
        if (!resync_tx && !frame->len) {
            ++tx_dropped;
            head = (head + 1U) % QUEUE_SIZE;
            --count;
            continue;
        }
        const uint8_t byte = resync_tx ? '\n' : (uint8_t)frame->bytes[offset];
        if (usart1_try_send_byte(byte) != USART_OK) break;
        last_progress_ms = now;
        if (resync_tx) {
            resync_tx = false;
        } else if (++offset == frame->len) {
            head = (head + 1U) % QUEUE_SIZE;
            --count;
            offset = 0U;
        }
    }
}

void app_uart_poll(void)
{
    if (!enabled) return;
    const uint32_t now = timebase_now_ms();
    const bool alarm = app_gas_alarm_active();
    if (alarm && !last_alarm) alert_pending = true;
    last_alarm = alarm;
    if (alert_pending && count < QUEUE_SIZE) {
        bt_alert(reserve(now));
        alert_pending = false;
    }
    bt_expire(&parser, now);
    for (unsigned i = 0; i < BYTE_BUDGET; ++i) {
        uint8_t byte;
        const usart_status_t result = usart1_try_receive_byte(&byte);
        if (result == USART_NO_DATA) break;
        if (result != USART_OK) {
            ++rx_errors;
            bt_desync(&parser);
            break;
        }
        const bt_command_t cmd = bt_feed(&parser, byte, now);
        if (cmd != BT_NONE) dispatch(cmd, now);
    }
    if (now - last_status_ms >= STATUS_PERIOD_MS && !count) {
        usart_stats_t stats;
        if (usart1_get_stats(&stats) == USART_OK) obs_stats = stats;
        send_status(now);
    }
    transmit(now);
}
