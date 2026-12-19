/** @file app_curtain.c
 * @brief Nối BH1750 và máy trạng thái rèm ở vòng chính.
 */
#include "app.h"
#include "clock_ms.h"
#include "stepper_tim.h"

#define CURTAIN_TRAVEL_STEPS 2000U /* Đo lại trên rèm thật. */
#define CURTAIN_JOG_STEPS 20U /* Một lần nhích, không tự lặp. */
#define CURTAIN_PERIOD_US 5000U

static const uint8_t coil_pins[4] = {1U, 2U, 3U, 4U};
static const int down_sign = -1; /* +1 tăng pha, -1 giảm pha. */
static const curtain_config_t calibration = {
    .travel = CURTAIN_TRAVEL_STEPS, .jog_steps = CURTAIN_JOG_STEPS,
    .dark_lux = 100U, .bright_lux = 300U, .period_us = CURTAIN_PERIOD_US
};
static curtain_t curtain;
static volatile bool obs_stepper_timer_ready;
/* Có thể ghi một lệnh qua Expressions trong CubeIDE khi thử trên bàn. */
static volatile curtain_command_t pending_command;

void app_curtain_init(uint32_t timer_hz)
{
    obs_stepper_timer_ready = stepper_tim_init(timer_hz, calibration.period_us);
    if (obs_stepper_timer_ready && (down_sign == 1 || down_sign == -1))
        (void)stepper_configure(coil_pins, down_sign == 1);
    (void)curtain_init(&curtain, &calibration);
}

bool app_curtain_request(curtain_command_t command)
{
    if (curtain.state == CURTAIN_DISABLED || command <= CURTAIN_NONE ||
        command > CURTAIN_JOG_DOWN ||
        (pending_command != CURTAIN_NONE && command != CURTAIN_STOP)) return false;
    pending_command = command;
    return true;
}

static bool service(void)
{
    curtain_input_t in = {.now_ms = timebase_now_ms()};
    in.lux_valid = app_light_read(in.now_ms, &in.lux);
    const curtain_command_t cmd = pending_command;
    pending_command = CURTAIN_NONE;
    return curtain_update(&curtain, in, cmd);
}

void app_curtain_poll(void) { (void)service(); }

bool app_curtain_execute(curtain_command_t command)
{
    return app_curtain_request(command) && service();
}

void app_curtain_status(bt_status_t *out)
{
    static const char *const names[] = {
        [CURTAIN_DISABLED] = "DISABLED", [CURTAIN_UNSET] = "UNSET",
        [CURTAIN_JOGGING] = "JOGGING", [CURTAIN_PAUSED] = "PAUSED",
        [CURTAIN_CLOSED] = "CLOSED", [CURTAIN_OPENING] = "OPENING",
        [CURTAIN_OPENED] = "OPENED", [CURTAIN_CLOSING] = "CLOSING",
        [CURTAIN_FAULT] = "FAULT"
    };
    out->curtain = names[curtain.state];
    out->automatic = curtain.automatic;
    out->position_known = curtain.position_known;
    if (curtain.position_known)
        out->percent = (uint8_t)((uint64_t)curtain.position * 100U / curtain.config.travel);
}
