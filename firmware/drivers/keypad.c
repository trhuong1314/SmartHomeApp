/*
 * keypad.c
 *
 *  Created on: 9 thg 12, 2026
 *      Author: truong
 */

#include "keypad.h"
#include "stm32f103xb.h"
#include <stddef.h>

/* K1: H3 dùng trọn PA0–PA7. Chỉ driver cần biết vị trí chân. */
#define KEYPAD_LINE_MASK (GPIO_BSRR_BS0 | GPIO_BSRR_BS1 | GPIO_BSRR_BS2 | GPIO_BSRR_BS3)
#define KEYPAD_COLUMN_MASK (GPIO_BSRR_BS4 | GPIO_BSRR_BS5 | GPIO_BSRR_BS6 | GPIO_BSRR_BS7)
#define KEYPAD_COLUMN_SHIFT GPIO_IDR_IDR4_Pos
#define KEYPAD_INPUT_MASK ((1UL << KEYPAD_COLUMN_COUNT) - 1UL)

#define KEYPAD_DEBOUNCE_MS          20UL
#define KEYPAD_MAX_FRAME_GAP_MS     12UL

typedef enum {
    WAIT_RELEASE = 0,
    DEBOUNCE_RELEASE,
    IDLE,
    DEBOUNCE_PRESS,
    HELD
} keypad_filter_state_t;

/* K2: gom trạng thái lọc, tách khỏi chỉ số hàng và khung thô. */
typedef struct {
    keypad_filter_state_t state;
    uint32_t since_ms;
    uint32_t frame_anchor_ms;
    char candidate;
    bool has_time_anchor;
    bool release_from_held;
} keypad_filter_t;

static keypad_filter_t filter;

/* Chỉ bỏ ứng viên, giữ mốc khung để vẫn nhận biết mất lịch. */
static void enter_wait_release(void)
{
    filter.state = WAIT_RELEASE;
    filter.candidate = '\0';
    filter.release_from_held = false;
}

/* K1: Mảng ánh xạ phím theo (hàng, cột) */
static const char keymap[KEYPAD_LINE_COUNT][KEYPAD_COLUMN_COUNT] = {
    {'1', '2', '3', 'A'},
    {'4', '5', '6', 'B'},
    {'7', '8', '9', 'C'},
    {'*', '0', '#', 'D'}
};

/* Trạng thái quét nội bộ giữa các bước của keypad_scan_step() */
static uint8_t  scan_line_index = 0U;
static uint16_t scan_frame_accum = 0U;

/**
 * @brief Chọn một đường quét (hàng 0..3), nhả tất cả hàng còn lại.
 * @note Dùng một lần ghi BSRR duy nhất: nửa thấp chỉ nhả ba hàng còn lại,
 *       nửa cao reset hàng được chọn về 0 (kéo thấp).
 */
static void select_line(uint8_t line)
{
    if (line >= KEYPAD_LINE_COUNT) {
        /* Nhả toàn bộ hàng nếu chỉ số không hợp lệ */
        GPIOA->BSRR = KEYPAD_LINE_MASK;
        return;
    }

    /* SỬA: BSx thắng BRx nếu ghi cả hai. Loại hàng chọn khỏi nhóm nhả. */
    const uint32_t selected = GPIO_BSRR_BS0 << line;
    GPIOA->BSRR = (KEYPAD_LINE_MASK & ~selected) | (GPIO_BSRR_BR0 << line);
}

/**
 * @brief Đọc trạng thái bốn đầu vào PA4-PA7, đảo mức để bit 1 là nhấn.
 * @return 4-bit kết quả (bit0 = PA4 ... bit3 = PA7).
 */
static uint8_t read_inputs(void)
{
    /* Đọc IDR một lần duy nhất */
    uint32_t idr = GPIOA->IDR;

    /* Tách PA4-PA7 về 4 bit thấp, rồi đảo mức */
    return (uint8_t)((~idr & KEYPAD_COLUMN_MASK) >> KEYPAD_COLUMN_SHIFT);
}

/**
 * @brief Thực hiện một bước quét ma trận (đọc hàng hiện tại, chuyển hàng kế).
 * @param frame Con trỏ nhận mặt nạ 16-bit khi hoàn tất 4 hàng.
 * @return true khi đã đủ 4 hàng và *frame đã sẵn sàng.
 */
static bool scan_step(uint16_t *frame)
{
    /* 1. Đọc kết quả 4 cột của hàng hiện tại */
    uint8_t inputs = read_inputs();

    /* 2. Ghép vào mặt nạ 16 bit (mỗi hàng 4 bit) */
    /* Mỗi hàng chỉ ghi một lần, bộ tích lũy đã được xóa ở đầu lượt. */
    scan_frame_accum |= (uint16_t)((uint32_t)inputs << (scan_line_index * KEYPAD_COLUMN_COUNT));

    /* 3. Chuyển sang hàng tiếp theo */
    scan_line_index++;

    /* 4. Nếu đủ 4 hàng, xuất kết quả và chuẩn bị lượt quét mới */
    if (scan_line_index >= KEYPAD_LINE_COUNT) {
        *frame = scan_frame_accum;
        scan_frame_accum = 0U;
        scan_line_index = 0U;
        select_line(0U); /* Chuẩn bị sẵn hàng 0 cho lượt sau */
        return true;
    }

    /* Chọn hàng kế tiếp cho bước sau */
    select_line(scan_line_index);
    return false;
}

/* K4: bỏ cả khung dở và lịch sử lọc, không ghi lại cấu hình GPIO. */
static void restart_scan(void)
{
    scan_line_index = 0U;
    scan_frame_accum = 0U;
    select_line(0U);
    filter = (keypad_filter_t){ .state = WAIT_RELEASE };
}

void keypad_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;
    (void)RCC->APB2ENR;

    /* K1: Đặt ODR0-7 = 1 qua BSRR trước khi cấu hình CRL:
     * - PA0-PA3 = 1: trạng thái nhả của output open-drain
     * - PA4-PA7 = 1: chọn pull-up nội cho input
     */
    GPIOA->BSRR = KEYPAD_LINE_MASK | KEYPAD_COLUMN_MASK;

    /* Cấu hình PA0-PA3: Output Open-Drain 2 MHz (MODE=10, CNF=01) -> nibble 0x6
     * Cấu hình PA4-PA7: Input Pull-up/Down (MODE=00, CNF=10)     -> nibble 0x8
     * Kết quả CRL = 0x88886666 (không chạm CRH)
     */
    /* SỬA: cả 8 chân thuộc H3 nên có thể ghi trọn CRL một lần. */
    GPIOA->CRL = GPIO_CRL_MODE0_1 | GPIO_CRL_CNF0_0 |
                 GPIO_CRL_MODE1_1 | GPIO_CRL_CNF1_0 |
                 GPIO_CRL_MODE2_1 | GPIO_CRL_CNF2_0 |
                 GPIO_CRL_MODE3_1 | GPIO_CRL_CNF3_0 |
                 GPIO_CRL_CNF4_1 | GPIO_CRL_CNF5_1 |
                 GPIO_CRL_CNF6_1 | GPIO_CRL_CNF7_1;

    restart_scan();
}

bool keypad_scan_step(uint16_t *frame)
{
    if (frame == NULL) {
        return false;
    }
    return scan_step(frame);
}

char keypad_decode_frame(uint16_t frame)
{
    /* SỬA: không chọn tùy tiện phím đầu tiên khi có nhiều bit. */
    if (frame == 0U || (frame & (frame - 1U)) != 0U) {
        return '\0';
    }

    /* Tìm bit 1 đầu tiên trong khung 16 bit */
    for (uint8_t line = 0U; line < KEYPAD_LINE_COUNT; ++line) {
        uint8_t row_bits = (uint8_t)((frame >> (line * KEYPAD_COLUMN_COUNT)) & KEYPAD_INPUT_MASK);
        for (uint8_t col = 0U; col < KEYPAD_COLUMN_COUNT; ++col) {
            if ((row_bits & (1U << col)) != 0U) {
                return keymap[line][col];
            }
        }
    }
    return 0;
}

static bool frame_overdue(uint32_t now_ms)
{
    return filter.has_time_anchor &&
           (uint32_t)(now_ms - filter.frame_anchor_ms) > KEYPAD_MAX_FRAME_GAP_MS;
}

keypad_event_t keypad_filter_frame(uint16_t frame, uint32_t now_ms)
{
    keypad_event_t event = { .type = KEYPAD_EVENT_NONE, .key = '\0' };

    /* Kiểm tra khoảng trống giữa hai khung hoàn chỉnh */
    if (frame_overdue(now_ms)) {
        enter_wait_release();
    }
    filter.frame_anchor_ms = now_ms;
    filter.has_time_anchor = true;

    /* Phân loại khung: 0 = trống, có ký tự = 1 phím, '\0' nhưng khác 0 = nhiều phím */
    char decoded = keypad_decode_frame(frame);

    switch (filter.state) {
    case WAIT_RELEASE:
        if (frame == 0U) {
            filter.state = DEBOUNCE_RELEASE;
            filter.since_ms = now_ms;
            filter.candidate = '\0';
            filter.release_from_held = false;
        }
        break;

    case DEBOUNCE_RELEASE:
        if (frame == 0U) {
            /* Giữ mốc bắt đầu nhả để đo đủ 20 ms. */
            if ((uint32_t)(now_ms - filter.since_ms) >= KEYPAD_DEBOUNCE_MS) {
                filter.state = IDLE;
                filter.candidate = '\0';
                filter.release_from_held = false;
            }
        } else {
            if (filter.candidate != '\0' && decoded == filter.candidate) {
                /* Dội nhả rồi quay lại đúng phím cũ */
                if (filter.release_from_held) {
                    filter.state = HELD;       /* Tiếp tục giữ, không phát PRESS lại */
                } else {
                    filter.state = DEBOUNCE_PRESS;
                    filter.since_ms = now_ms;   /* Bắt đầu lại xác nhận */
                }
            } else if (filter.candidate != '\0') {
                /* Đổi phím hoặc nhiều phím trong lúc chờ nhả */
                enter_wait_release();
                event.type = KEYPAD_EVENT_INVALID;
            } else {
                /* Đang chờ nhả sau lỗi, gặp phím vẫn giữ trạng thái chờ nhả */
                enter_wait_release();
            }
        }
        break;

    case IDLE:
        if (frame != 0U) {
            if (decoded != '\0') {
                filter.candidate = decoded;
                filter.state = DEBOUNCE_PRESS;
                filter.since_ms = now_ms;
            } else {
                /* Nhiều phím cùng lúc */
                enter_wait_release();
                event.type = KEYPAD_EVENT_INVALID;
            }
        }
        break;

    case DEBOUNCE_PRESS:
        if (frame == 0U) {
            /* Nhả trước khi đủ 20 ms xác nhận */
            filter.state = DEBOUNCE_RELEASE;
            filter.since_ms = now_ms;
            filter.release_from_held = false;
        } else if (decoded != '\0' && decoded == filter.candidate) {
            if ((uint32_t)(now_ms - filter.since_ms) >= KEYPAD_DEBOUNCE_MS) {
                filter.state = HELD;
                event.type = KEYPAD_EVENT_PRESS;
                event.key = filter.candidate;
            }
        } else {
            /* Nhiều phím hoặc đổi phím trực tiếp chưa nhả */
            enter_wait_release();
            event.type = KEYPAD_EVENT_INVALID;
        }
        break;

    case HELD:
        if (frame == 0U) {
            filter.state = DEBOUNCE_RELEASE;
            filter.since_ms = now_ms;
            filter.release_from_held = true;
        } else if (decoded != filter.candidate) {
            /* Đổi phím hoặc nhiều phím khi đang giữ */
            enter_wait_release();
            event.type = KEYPAD_EVENT_INVALID;
        }
        break;

    default:
        /* Phục hồi trạng thái an toàn nếu biến trạng thái bị hỏng */
        enter_wait_release();
        event.type = KEYPAD_EVENT_INVALID;
        break;
    }

    return event;
}

keypad_event_t keypad_poll(uint32_t now_ms)
{
    uint16_t frame;
    keypad_event_t event = { .type = KEYPAD_EVENT_NONE };
    /* Kiểm tra trước khi đọc hàng, kể cả lúc đang ghép dở. */
    if (!filter.has_time_anchor) {
        /* Lấy lần gọi đầu làm mốc tạm để giới hạn cả khung đầu tiên. */
        filter.frame_anchor_ms = now_ms;
        filter.has_time_anchor = true;
    } else if (frame_overdue(now_ms)) {
        restart_scan();
        event.type = KEYPAD_EVENT_GAP;
        return event;
    }
    if (keypad_scan_step(&frame)) {
        event = keypad_filter_frame(frame, now_ms);
    }
    return event;
}
