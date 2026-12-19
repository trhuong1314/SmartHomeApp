/* Dùng lịch thật và gas_alarm thật. Thay ngoại vi bằng dữ liệu có kiểm soát. */
#include <assert.h>
#include "app.h"
#include "clock_ms.h"
#include "adc.h"
#include "alarm_io.h"
#include "bh1750.h"
#include "i2c.h"
#include "dht11_tim3.h"

#define CLOCK_HZ 8000000U
static uint32_t now;
static unsigned light_requests, light_reads, starts, aborts, calibrations, phase;
static bool calibrated, timeout, aborted;

uint32_t timebase_now_ms(void) { return now; }
void app_curtain_poll(void) { assert(phase == 0); phase = 1; }
void app_door_scan(void) { assert(!app_gas_adc_pending()); }
void app_door_poll(void) { assert(phase == 1); phase = 2; }
void app_led_poll(void) { assert(phase == 2); phase = 3; }
void app_uart_poll(void) { assert(phase == 3); phase = 4; }

void app_display_poll(bool allow_bus)
{
    assert(phase == 4 && allow_bus != app_gas_adc_pending());
    phase = 5;
}

void alarm_io_init(void) {}
void alarm_io_set_buzzer(bool on) { assert(!on); }
void alarm_io_set_fan(bool on) { assert(!on); }
adc_status_t adc_init_start(uint32_t hz, uint32_t ms)
{
    assert(hz == CLOCK_HZ && ms == now);
    ++calibrations;
    return ADC_BUSY;
}
adc_status_t adc_init_poll(uint32_t ms)
{
    assert(ms == now);
    return calibrated ? ADC_OK : ADC_BUSY;
}
adc_status_t adc_start(uint32_t ms) { assert(ms == now); return ADC_OK; }
adc_status_t adc_try_read(uint32_t ms, uint16_t *raw)
{
    assert(ms == now);
    if (timeout) return ADC_TIMEOUT;
    *raw = 100U;
    return ADC_OK;
}

void i2c_init(void) {}
void bh1750_init(void) {}
bh1750_status_t bh1750_try_read(uint32_t ms, uint16_t *lux)
{
    *lux = 350U;
    assert(ms == now && !app_gas_adc_pending());
    ++light_reads;
    if (light_reads == 1U) return BH1750_OK;
    if (light_reads == 2U) return BH1750_ERROR;
    return BH1750_BUSY;
}
bh1750_status_t bh1750_start_measure(void)
{
    assert(!app_gas_adc_pending());
    ++light_requests;
    return BH1750_OK;
}
dht11_status_t dht11_tim3_init(uint32_t hz) { assert(hz == CLOCK_HZ); return DHT11_OK; }
dht11_status_t dht11_tim3_start(void) { ++starts; return DHT11_OK; }
void dht11_tim3_abort_if_busy(void) { aborted = true; ++aborts; }
dht11_status_t dht11_tim3_try_read(uint8_t *temp, uint8_t *humi)
{
    (void)temp;
    (void)humi;
    return aborted ? DHT11_TIMEOUT : DHT11_BUSY;
}

static void run(uint32_t elapsed)
{
    now = UINT32_MAX - 500U + elapsed; /* Đi qua biên quay vòng tick. */
    phase = 0;
    app_run_once();
    assert(phase == 5);
}

int main(void)
{
    now = UINT32_MAX - 500U;
    app_gas_init(CLOCK_HZ);
    app_dht_init(CLOCK_HZ);
    app_light_init();
    run(0);
    assert(light_reads == 0 && app_gas_adc_pending());
    calibrated = true;
    run(1);
    assert(light_reads == 1);
    uint16_t lux;
    assert(app_light_read(now, &lux) && lux == 350U);
    assert(!app_light_read(now + 2000U, &lux));
    run(1000); /* Đến lịch BH1750 đúng lúc ADC bắt đầu đo. */
    assert(light_reads == 1 && light_requests == 0 && app_gas_adc_pending());
    run(1001);
    assert(light_reads == 2 && light_requests == 1);
    assert(!app_light_read(now, &lux));
    run(1500);
    timeout = true;
    run(1505);
    assert(!app_gas_adc_pending());
    run(2499);
    assert(starts == 0 && calibrations == 1);
    run(2500);
    assert(starts == 1);
    run(2505);
    assert(calibrations == 2 && app_gas_adc_pending());
    run(2529);
    assert(aborts == 0);
    run(2530);
    run(2531);
    assert(aborts == 1 && starts == 1);
    return 0;
}
