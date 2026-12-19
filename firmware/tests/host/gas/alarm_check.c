/* Thử module thật trên PC bằng mẫu và thời gian giả. */
#include "gas_alarm.h"
#include <assert.h>
#include <stdio.h>

static gas_alarm_t ctx;
static uint32_t origin;
static unsigned checks;
static const gas_config_t cfg = {
    .high_raw = 2000, .low_raw = 1800, .warmup_ms = 0,
    .max_gap_ms = 250, .trigger_ms = 1000, .clear_ms = 2000
};

static void init(uint32_t warmup)
{
    gas_config_t c = cfg;
    c.warmup_ms = warmup;
    assert(gas_alarm_init_config(&ctx, &c, origin));
}

static void check(uint32_t ms, gas_event_t event, uint16_t raw,
                  gas_sensor_state_t sensor, gas_state_t alarm)
{
    gas_status_t out = gas_alarm_step(&ctx, event, raw, origin + ms);
    assert(out.sensor_state == sensor && out.alarm_state == alarm);
    assert(out.sample_valid == (sensor == GAS_SENSOR_READY));
    ++checks;
}

static void sample(uint32_t ms, uint16_t raw, gas_state_t alarm)
{
    check(ms, GAS_SAMPLE, raw, GAS_SENSOR_READY, alarm);
}

static void test_config(void)
{
    assert(!gas_alarm_init_config(NULL, &cfg, 0));
    assert(gas_alarm_step(NULL, GAS_TICK, 0, 0).alarm_state == GAS_STATE_INVALID);
    init(0);
    assert(!gas_alarm_init_config(&ctx, NULL, 0));
    check(0, GAS_SAMPLE, 2000, GAS_SENSOR_FAULT, GAS_STATE_INVALID);
    gas_config_t invalid[6] = {cfg, cfg, cfg, cfg, cfg, cfg};
    invalid[0].high_raw = 4096;
    invalid[1].high_raw = 1800;
    invalid[2].low_raw = 2100;
    invalid[3].trigger_ms = 0;
    invalid[4].clear_ms = 0;
    invalid[5].max_gap_ms = 0;
    for (unsigned i = 0; i < 6; ++i) {
        init(0);
        assert(!gas_alarm_init_config(&ctx, &invalid[i], 0));
        assert(!ctx.initialized && !ctx.has_sample);
        check(0, GAS_TICK, 0, GAS_SENSOR_FAULT, GAS_STATE_INVALID);
    }
}

static void test_time(void)
{
    init(1000);
    check(10, GAS_ERROR, 0, GAS_SENSOR_FAULT, GAS_STATE_NORMAL);
    check(100, GAS_SAMPLE, 2100, GAS_SENSOR_WARMUP, GAS_STATE_NORMAL);
    check(999, GAS_SAMPLE, 4095, GAS_SENSOR_WARMUP, GAS_STATE_NORMAL);
    check(1000, GAS_TICK, 0, GAS_SENSOR_WAIT_SAMPLE, GAS_STATE_NORMAL);
    check(1249, GAS_TICK, 0, GAS_SENSOR_WAIT_SAMPLE, GAS_STATE_NORMAL);
    check(1250, GAS_TICK, 0, GAS_SENSOR_FAULT, GAS_STATE_NORMAL);
    init(1000);
    check(1500, GAS_TICK, 0, GAS_SENSOR_FAULT, GAS_STATE_NORMAL);
    init(0);
    check(250, GAS_TICK, 0, GAS_SENSOR_FAULT, GAS_STATE_NORMAL);
    sample(300, 1999, GAS_STATE_NORMAL);
    sample(400, 2000, GAS_STATE_WARNING);
    check(649, GAS_TICK, 4095, GAS_SENSOR_READY, GAS_STATE_WARNING);
    check(650, GAS_TICK, 4095, GAS_SENSOR_FAULT, GAS_STATE_NORMAL);
    sample(700, 2001, GAS_STATE_WARNING);
    sample(60700, 2001, GAS_STATE_WARNING);
    check(60701, GAS_ERROR, 0, GAS_SENSOR_FAULT, GAS_STATE_NORMAL);
    check(60702, GAS_SAMPLE, 4096, GAS_SENSOR_FAULT, GAS_STATE_NORMAL);
    check(60703, (gas_event_t)99, 2100, GAS_SENSOR_FAULT, GAS_STATE_NORMAL);
}

static void test_recovery(void)
{
    init(0);
    for (unsigned t = 0; t < 1000; t += 100) sample(t, 2000, GAS_STATE_WARNING);
    sample(999, 2001, GAS_STATE_WARNING);
    check(1000, GAS_TICK, 0, GAS_SENSOR_READY, GAS_STATE_WARNING);
    sample(1000, 2000, GAS_STATE_ALARM);
    sample(1100, 1999, GAS_STATE_ALARM);
    check(1200, GAS_ERROR, 0, GAS_SENSOR_FAULT, GAS_STATE_ALARM);
    sample(1300, 1900, GAS_STATE_ALARM);
    sample(1550, 2100, GAS_STATE_ALARM);
    sample(1650, 1800, GAS_STATE_CLEAR_PENDING);
    check(1750, GAS_ERROR, 0, GAS_SENSOR_FAULT, GAS_STATE_ALARM);
    sample(1850, 1799, GAS_STATE_CLEAR_PENDING);
    sample(1950, 1801, GAS_STATE_ALARM);
    for (unsigned t = 2000; t < 4000; t += 100) sample(t, 1800, GAS_STATE_CLEAR_PENDING);
    sample(3999, 1800, GAS_STATE_CLEAR_PENDING);
    check(4000, GAS_TICK, 0, GAS_SENSOR_READY, GAS_STATE_CLEAR_PENDING);
    sample(4000, 1800, GAS_STATE_NORMAL);
}

int main(void)
{
    test_config();
    const uint32_t starts[] = {0U, UINT32_MAX - 500U, UINT32_MAX - 1200U, UINT32_MAX - 3000U};
    for (unsigned i = 0; i < sizeof starts / sizeof starts[0]; ++i) {
        origin = starts[i];
        test_time();
        test_recovery();
    }
    printf("PASS: %u gas status checks + config\n", checks);
    return 0;
}
