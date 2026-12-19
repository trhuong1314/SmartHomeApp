/** @file stepper_phase.h
 * @brief Tính trước lệnh GPIO nội bộ, không truy cập phần cứng.
 */
#ifndef DRIVERS_STEPPER_PHASE_H
#define DRIVERS_STEPPER_PHASE_H
#include <stdbool.h>
#include <stdint.h>
#include "stm32f103xb.h"

#define STEPPER_PHASE_COUNT 8U
#define STEPPER_COIL_COUNT 4U

typedef struct {
    uint32_t port_a;
    uint32_t port_b;
} stepper_phase_t;

/** @brief Đổi số chân H4 của từng cuộn A..D thành bảng ghi BSRR.
 * @return false nếu thiếu bảng, trùng chân hoặc số chân ngoài 1..4.
 */
static inline bool stepper_build_phases(const uint8_t *h4, stepper_phase_t *out)
{
    static const uint8_t masks[STEPPER_PHASE_COUNT] = {
        0x1U, 0x3U, 0x2U, 0x6U, 0x4U, 0xCU, 0x8U, 0x9U
    };
    static const stepper_phase_t on[STEPPER_COIL_COUNT] = {
        {0U, GPIO_BSRR_BS5}, {0U, GPIO_BSRR_BS4},
        {0U, GPIO_BSRR_BS3}, {GPIO_BSRR_BS15, 0U}
    };
    uint32_t used = 0U;
    if (!h4 || !out) {
        return false;
    }
    for (unsigned c = 0; c < STEPPER_COIL_COUNT; ++c) {
        if (h4[c] < 1U || h4[c] > STEPPER_COIL_COUNT ||
            (used & (1U << h4[c])) != 0U) {
            return false;
        }
        used |= 1U << h4[c];
    }
    for (unsigned i = 0; i < STEPPER_PHASE_COUNT; ++i) {
        stepper_phase_t phase = {0U, 0U};
        for (unsigned c = 0; c < STEPPER_COIL_COUNT; ++c) {
            const stepper_phase_t pin = on[h4[c] - 1U];
            /* Nửa trên BSRR hạ chân, nửa dưới nâng chân. */
            const unsigned shift = (masks[i] & (1U << c)) ? 0U : 16U;
            phase.port_a |= pin.port_a << shift;
            phase.port_b |= pin.port_b << shift;
        }
        out[i] = phase;
    }
    return true;
}
#endif
