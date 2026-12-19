/* Chạy ứng dụng, module và ISR thật với thanh ghi TIM2/GPIO giả. */
#include "mock_stepper.h"
#include "../../modules/curtain_control.c"
#include "../../app_baremetal/app_curtain.c"

static uint32_t now;
static uint16_t light;
static bool valid;
uint32_t timebase_now_ms(void) { return now; }
bool app_light_read(uint32_t ms, uint16_t *lux)
{
    assert(ms == now);
    *lux = light;
    return valid;
}

static void run(unsigned ticks)
{
    while (ticks--) {
        now += 5U;
        port_a.IDR ^= GPIO_IDR_IDR11;
        if (timer.CR1 & TIM_CR1_CEN) fire_tick();
        app_curtain_poll();
        assert(!curtain.position_known || curtain.position <= calibration.travel);
    }
}

static void check(curtain_state_t state, int percent)
{
    bt_status_t out = {0};
    app_curtain_status(&out);
    assert(curtain.state == state);
    assert(out.position_known == (percent >= 0));
    if (percent >= 0) assert(out.percent == percent);
    assert(!(timer.CR1 & TIM_CR1_CEN));
}

int main(void)
{
    port_a.CRH = 0x12345678U;
    app_curtain_init(8000000U);
    assert(obs_stepper_timer_ready && port_a.CRH == 0x12345678U);
    check(CURTAIN_UNSET, -1);
    curtain_config_t bad = calibration;
    curtain_t invalid;
    bad.travel = 0U;
    assert(!curtain_init(&invalid, &bad));
    bad.travel = UINT32_MAX;
    assert(!curtain_init(&invalid, &bad));
    assert(!app_curtain_execute(CURTAIN_OPEN));
    assert(!app_curtain_execute(CURTAIN_CLOSE));
    assert(!app_curtain_execute(CURTAIN_AUTO));
    assert(app_curtain_execute(CURTAIN_JOG_UP));
    assert(!app_curtain_execute(CURTAIN_SET_CLOSED));
    assert(!app_curtain_execute(CURTAIN_JOG_DOWN));
    run(calibration.jog_steps + 1U);
    check(CURTAIN_UNSET, -1);
    assert(app_curtain_execute(CURTAIN_JOG_DOWN));
    run(1);
    assert(app_curtain_execute(CURTAIN_STOP));
    check(CURTAIN_UNSET, -1);
    assert(app_curtain_execute(CURTAIN_SET_CLOSED));
    check(CURTAIN_CLOSED, 0);
    assert(!app_curtain_execute(CURTAIN_JOG_UP));
    assert(!app_curtain_execute(CURTAIN_SET_OPEN));
    assert(app_curtain_execute(CURTAIN_CLOSE));
    check(CURTAIN_CLOSED, 0);
    assert(app_curtain_execute(CURTAIN_OPEN));
    assert(!app_curtain_execute(CURTAIN_CLOSE));
    const unsigned quarter = calibration.travel / 4U;
    run(quarter - 1U);
    fire_tick(); /* Bước sát STOP, vòng chính chưa kịp đọc. */
    assert(app_curtain_execute(CURTAIN_STOP));
    check(CURTAIN_PAUSED, 25);
    assert(curtain.position == quarter && !curtain.automatic);
    assert(app_curtain_execute(CURTAIN_OPEN));
    assert(motion.remaining == calibration.travel - quarter);
    run(calibration.travel - quarter + 1U);
    check(CURTAIN_OPENED, 100);
    assert(app_curtain_execute(CURTAIN_OPEN));
    check(CURTAIN_OPENED, 100);
    assert(app_curtain_execute(CURTAIN_CLOSE));
    run(quarter);
    assert(app_curtain_execute(CURTAIN_STOP));
    check(CURTAIN_PAUSED, 75);
    assert(app_curtain_execute(CURTAIN_CLOSE));
    assert(motion.remaining == calibration.travel - quarter);
    run(calibration.travel - quarter + 1U);
    check(CURTAIN_CLOSED, 0);
    assert(app_curtain_execute(CURTAIN_AUTO));
    light = 301U;
    run(605);
    check(CURTAIN_CLOSED, 0);
    valid = true;
    run(500);
    light = 200U;
    run(10);
    light = 300U;
    run(600);
    check(CURTAIN_CLOSED, 0);
    run(1);
    assert(curtain.state == CURTAIN_OPENING);
    run(calibration.travel + 1U);
    check(CURTAIN_OPENED, 100);
    light = 100U;
    run(601);
    assert(curtain.state == CURTAIN_CLOSING);
    assert(app_curtain_execute(CURTAIN_STOP));
    run(700);
    check(CURTAIN_OPENED, 100);
    assert(app_curtain_execute(CURTAIN_CAL));
    check(CURTAIN_UNSET, -1);
    assert(app_curtain_execute(CURTAIN_SET_OPEN));
    check(CURTAIN_OPENED, 100);
    now = UINT32_MAX - 60U;
    assert(app_curtain_execute(CURTAIN_CLOSE));
    now += 200U; /* Tick hệ thống chạy nhưng TIM2 không tiến. */
    app_curtain_poll();
    check(CURTAIN_FAULT, -1);
    assert(curtain.error == CURTAIN_TIMEOUT);
    assert(!app_curtain_execute(CURTAIN_OPEN));
    assert(app_curtain_execute(CURTAIN_CAL));
    check(CURTAIN_UNSET, -1);
    puts("PASS: manual reference, jog, fixed travel, pause, resume, lux, timeout");
    return 0;
}
