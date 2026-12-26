/* Thử parser và đường truyền thật từ app_uart với USART giả. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../app_baremetal/app_uart.c"

static const char *rx = "";
static char wire[2048];
static unsigned written, stops, closes;
static bool blocked, bad_rx, alarming;
static uint32_t clock_ms;

uint32_t timebase_now_ms(void) { return clock_ms; }
usart_status_t usart1_init(uint32_t hz, uint32_t baud)
{
    assert(hz == 8000000U && baud == 9600U);
    return USART_OK;
}
usart_status_t usart1_try_receive_byte(uint8_t *b)
{
    if (bad_rx) { bad_rx = false; return USART_RX_ERROR; }
    if (!*rx) return USART_NO_DATA;
    *b = (uint8_t)*rx++;
    return USART_OK;
}
usart_status_t usart1_try_send_byte(uint8_t b)
{
    if (blocked) return USART_BUSY;
    assert(written + 1U < sizeof wire);
    wire[written++] = (char)b;
    wire[written] = '\0';
    return USART_OK;
}
usart_status_t usart1_get_stats(usart_stats_t *out)
{
    *out = (usart_stats_t){0};
    return USART_OK;
}
bool app_gas_alarm_active(void) { return alarming; }
void app_gas_status(bt_status_t *s, uint32_t ms)
{
    (void)ms;
    s->alarm = alarming;
    s->gas_valid = true;
    s->gas_raw = 2100U;
}
void app_environment_status(bt_status_t *s, uint32_t ms)
{
    (void)ms;
    s->dht_valid = s->lux_valid = true;
    s->temp = 27U;
    s->humidity = 65U;
    s->lux = 0U;
}
void app_curtain_status(bt_status_t *s)
{
    s->curtain = "OPENED";
    s->position_known = true;
    s->percent = 100U;
}
bool app_curtain_execute(curtain_command_t cmd)
{
    if (cmd == CURTAIN_STOP) ++stops;
    return cmd != CURTAIN_OPEN;
}
const char *app_door_status(void) { return "ON"; }
bool app_door_open(void) { return true; }
bool app_door_close(void) { ++closes; return true; }

static void poll(const char *bytes)
{
    rx = bytes;
    for (unsigned i = 0; i < 20U; ++i) app_uart_poll();
    assert(!*rx);
}
static void expect(const char *str)
{
    assert(!strcmp(wire, str));
    written = 0;
    wire[0] = '\0';
}

int main(void)
{
    clock_ms = UINT32_MAX - 100U;
    app_uart_init(8000000U);
    poll("LOCK:");
    poll("CLOSE\r\nCURTAIN:OPEN\n");
    expect("ACK:LOCK:CLOSE\nNACK:CURTAIN:OPEN:ERR08\n");
    poll("LOCK:OPEN\nFAN:OFF\nGAS:ALARM:OFF\n");
    expect("ACK:LOCK:OPEN\nNACK:FAN:OFF:ERR07\nNACK:GAS:ALARM:OFF:ERR07\n");
    poll("LOCK:");
    clock_ms += 250U;
    poll("CLOSE\n");
    expect("NACK:FRAME:INVALID:ERR05\n");
    bad_rx = true;
    poll("LOCK:CLOSE\nESTOP\n");
    expect("NACK:FRAME:INVALID:ERR05\nACK:ESTOP\n");
    poll("1234567890123456789012345LOCK:CLOSE\nLOCK:\rCLOSE\n\n");
    expect("NACK:FRAME:INVALID:ERR05\nNACK:FRAME:INVALID:ERR05\n");
    assert(closes == 1U && stops == 1U);
    blocked = true;
    poll("STATUS:GET\nSTATUS:GET\nSTATUS:GET\nCURTAIN:STOP\n");
    assert(stops == 2U && tx_dropped == 1U);
    clock_ms += 301U;
    poll("");
    assert(tx_stalls == 1U);
    blocked = false;
    poll("CURTAIN:SETCLOSED\n");
    expect("\nACK:CURTAIN:SETCLOSED\n");
    poll("CURTAIN:HOME\n");
    expect("NACK:FRAME:INVALID:ERR05\n");
    poll("CURTAIN:CAL\nCURTAIN:JOGUP\n");
    expect("ACK:CURTAIN:CAL\nACK:CURTAIN:JOGUP\n");
    poll("CURTAIN:JOGDOWN\nCURTAIN:SETOPEN\n");
    expect("ACK:CURTAIN:JOGDOWN\nACK:CURTAIN:SETOPEN\n");
    alarming = true;
    poll("STATUS:GET\nLOCK:CLOSE\n");
    assert(!strcmp(wire, "EVENT:GAS:ALERT\nSTATUS:T=27:H=65:LUX=0:RAW=2100:ALARM=ON:FAN=ON:LOCK=ON:STATE=OPENED:CUR=100:MODE=MANUAL\nACK:LOCK:CLOSE\n"));
    poll("LOCK:OPEN\n");
    printf("%s", wire);
    assert(strstr(wire, "ACK:LOCK:OPEN\n"));
    written = 0;
    clock_ms += 1000U;
    poll("");
    assert(!strncmp(wire, "STATUS:", 7U) && !strstr(wire, "EVENT:"));
    return 0;
}
