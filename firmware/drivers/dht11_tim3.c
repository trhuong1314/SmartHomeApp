/* TIM3 1 MHz: CH1 hẹn START/timeout, CH3 thu cạnh xuống PB0. */
#include "dht11_tim3.h"
#include "stm32f103xb.h"
#include <stdbool.h>

#define DHT11_DATA_PORT GPIOB

#define DHT11_TIMER_HZ 1000000UL
#define DHT11_TIMER_MAX UINT16_MAX
#define DHT11_START_LOW_US 19000U
/* B4.1: thời gian tối đa cho toàn bộ khung sau khi nhả dây */
#define DHT11_FRAME_TIMEOUT_US 6000U
#define DHT11_TIM3_IRQ_PRIORITY 5U

/* Một task hoặc vòng chính sở hữu driver. ISR B4 sẽ cập nhật trạng thái. */
typedef enum {
    DHT11_TIM3_NOT_READY = 0,
    DHT11_TIM3_READY,
    DHT11_TIM3_START_LOW,
    /* B4.1: bổ sung các trạng thái thu khung và bàn giao */
    DHT11_TIM3_RECEIVING,
    DHT11_TIM3_FRAME_READY,
    DHT11_TIM3_ERROR
} dht11_tim3_state_t;

static volatile dht11_tim3_state_t tim3_state = DHT11_TIM3_NOT_READY;
/* SỬA: không kéo DATA thấp nếu chưa có đường nhả dây ở B4. */
static bool irq_ready = false;

/* B4.1: bộ đệm đóng băng và trạng thái lỗi của khung đang/đã thu */
static volatile uint16_t capture_edges[DHT11_EDGE_COUNT];
static volatile uint8_t capture_count = 0U;
static volatile dht11_status_t capture_error = DHT11_OK;

static void release_data(void)
{
    DHT11_DATA_PORT->BSRR = GPIO_BSRR_BS0;
}

static void prepare_data_output(void)
{
    /* SỬA: nạp mức nhả trước khi đổi CRL, tránh xung thấp do ODR cũ.
     * Open-drain 2 MHz đủ cho START. Chỉ đổi cấu hình PB0. */
    release_data();
    uint32_t crl = DHT11_DATA_PORT->CRL;
    crl &= ~(GPIO_CRL_MODE0 | GPIO_CRL_CNF0);
    DHT11_DATA_PORT->CRL = crl | GPIO_CRL_MODE0_1 | GPIO_CRL_CNF0_0;
}

/* SỬA: C99 cần khai báo trước lời gọi trong begin_capture. */
static void finish_capture(dht11_status_t result);

/* B4.1/B4.2: bắt đầu pha thu cạnh từ ngắt CC1 trong START_LOW */
static void begin_capture(void)
{
    /* Tắt yêu cầu CC1 cũ và xóa CC1IF trước khi đổi cấu hình */
    TIM3->DIER &= ~TIM_DIER_CC1IE;
    TIM3->SR = (uint16_t)~TIM_SR_CC1IF;

    /* Chuẩn bị CH3 và dọn cờ cũ trước khi nhả DATA để không mất cạnh phản hồi */
    TIM3->CCER &= ~TIM_CCER_CC3E;
    TIM3->SR = (uint16_t)~(TIM_SR_CC3IF | TIM_SR_CC3OF);

    /* SỬA: tính CRL trước, nhả PB0 bằng cách chuyển sang input.
     * Mở CH3 ngay sau đó, trước khi tính timeout. Không xóa CC3IF
     * sau khi nhả dây vì có thể đã nhận được cạnh phản hồi đầu tiên. */
    uint32_t crl = DHT11_DATA_PORT->CRL;
    crl &= ~(GPIO_CRL_MODE0 | GPIO_CRL_CNF0);
    uint16_t release_cnt = (uint16_t)TIM3->CNT;
    DHT11_DATA_PORT->CRL = crl | GPIO_CRL_CNF0_0;
    TIM3->CCER |= TIM_CCER_CC3E;
    release_data(); /* Nạp lại ODR ở mức nhả cho lần START tiếp theo. */

    /* CH1 chuyển từ hẹn nhả dây sang giới hạn toàn khung. */
    TIM3->CCR1 = (uint16_t)(release_cnt + DHT11_FRAME_TIMEOUT_US);
    TIM3->SR = (uint16_t)~TIM_SR_CC1IF;

    /* Kiểm tra nếu đã lỡ hạn ngay khi lập lịch, không chờ thêm vòng */
    if ((uint16_t)(TIM3->CNT - release_cnt) >= DHT11_FRAME_TIMEOUT_US) {
        finish_capture(DHT11_TIMEOUT);
        return;
    }

    tim3_state = DHT11_TIM3_RECEIVING;

    /* Chỉ mở yêu cầu ngắt sau khi trạng thái đã sẵn sàng. */
    TIM3->DIER |= (TIM_DIER_CC3IE | TIM_DIER_CC1IE);
}

/* B4.2: kết thúc khung, tắt nguồn ngắt, nhả dây, đóng băng bộ đệm và công bố */
static void finish_capture(dht11_status_t result)
{
    /* Tắt kênh thu cạnh và các nguồn ngắt của khung */
    TIM3->CCER &= ~TIM_CCER_CC3E;
    TIM3->DIER &= ~(TIM_DIER_CC1IE | TIM_DIER_CC3IE);

    /* Nhả DATA về mức nghỉ */
    release_data();

    /* Xóa các cờ liên quan bằng kiểu rc_w0 */
    TIM3->SR = (uint16_t)~(TIM_SR_CC1IF | TIM_SR_CC3IF | TIM_SR_CC3OF);

    /* Lưu lỗi trước rồi mới công bố trạng thái */
    capture_error = result;
    if (result == DHT11_OK) {
        tim3_state = DHT11_TIM3_FRAME_READY;
    } else {
        tim3_state = DHT11_TIM3_ERROR;
    }
}

/* B4.2: ISR xử lý CC1 (hết 19ms / timeout khung) và CC3 (cạnh xuống) */
void TIM3_IRQHandler(void)
{
    uint32_t sr = TIM3->SR;
    uint32_t dier = TIM3->DIER;

    /* SỬA: cờ cũ của CH3 đang tắt không được che mất CC1 nhả DATA. */
    if (tim3_state == DHT11_TIM3_RECEIVING && (dier & TIM_DIER_CC3IE) &&
        (sr & TIM_SR_CC3OF)) {
        finish_capture(DHT11_OVERCAPTURE);
        return;
    }

    /* 2. Xử lý CC1 đang bật */
    if ((sr & TIM_SR_CC1IF) != 0U && (dier & TIM_DIER_CC1IE) != 0U) {
        if (tim3_state == DHT11_TIM3_START_LOW) {
            /* Hết 19 ms kéo thấp -> nhả dây và bắt đầu thu */
            begin_capture();
        } else if (tim3_state == DHT11_TIM3_RECEIVING) {
            /* Quá 6000 us khung chưa xong -> timeout */
            finish_capture(DHT11_TIMEOUT);
        } else {
            /* Trạng thái không mong đợi: tắt nguồn CC1IE cho an toàn */
            TIM3->DIER &= ~TIM_DIER_CC1IE;
            TIM3->SR = (uint16_t)~TIM_SR_CC1IF;
        }
        /* Không dùng lại ảnh SR cũ sau khi đổi pha hoặc timeout. */
        return;
    }

    /* 3. Xử lý CC3 đang bật trong lúc thu cạnh */
    if ((sr & TIM_SR_CC3IF) != 0U && (dier & TIM_DIER_CC3IE) != 0U &&
        tim3_state == DHT11_TIM3_RECEIVING) {
        /* Đọc CCR3 đúng một lần, tự động xóa CC3IF */
        uint16_t edge = (uint16_t)TIM3->CCR3;

        /* Kiểm tra lại CC3OF nếu có cạnh mới vừa tới trong lúc phục vụ */
        if ((TIM3->SR & TIM_SR_CC3OF) != 0U) {
            finish_capture(DHT11_OVERCAPTURE);
            return;
        }

        if (capture_count < DHT11_EDGE_COUNT) {
            capture_edges[capture_count] = edge;
            capture_count++;
            if (capture_count == DHT11_EDGE_COUNT) {
                finish_capture(DHT11_OK);
            }
        } else {
            /* Vượt quá số cạnh mong đợi -> loại khung */
            finish_capture(DHT11_OVERCAPTURE);
        }
    }
}

dht11_status_t dht11_tim3_init(uint32_t timer_clock_hz)
{
    /* SỬA: không xóa trạng thái khi init lỗi hoặc còn giao dịch. */
    if (tim3_state != DHT11_TIM3_NOT_READY && tim3_state != DHT11_TIM3_READY) {
        return DHT11_BUSY;
    }
    if (timer_clock_hz == 0U || (timer_clock_hz % DHT11_TIMER_HZ) != 0U) {
        return DHT11_INVALID_ARG;
    }
    uint32_t psc_val = (timer_clock_hz / DHT11_TIMER_HZ) - 1U;
    if (psc_val > DHT11_TIMER_MAX) {
        return DHT11_INVALID_ARG;
    }

    irq_ready = false;
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    (void)RCC->APB1ENR;
    (void)RCC->APB2ENR;

    /* B4.1: tắt NVIC trước khi cấu hình timer */
    NVIC_DisableIRQ(TIM3_IRQn);

    /* TIM3 dành riêng cho DHT11. Chặn nguồn ngắt trước khi nạp UG. */
    TIM3->DIER = 0U;
    TIM3->CR1 = 0U;
    TIM3->SMCR = 0U;
    /* SỬA: tắt CH1/CH3 trước khi ghi CCxS. Giữ các trường CH2/CH4. */
    TIM3->CCER &= ~(TIM_CCER_CC1E | TIM_CCER_CC1P |
                    TIM_CCER_CC3E | TIM_CCER_CC3P);
    prepare_data_output();

    TIM3->PSC = (uint16_t)psc_val;
    TIM3->ARR = DHT11_TIMER_MAX;
    TIM3->CNT = 0U;

    TIM3->EGR = TIM_EGR_UG; // Ghi trực tiếp, không dùng |=
    TIM3->SR = 0U;           // Xóa sạch mọi cờ sau UG

    /* CH3 nối TI3, thu cạnh xuống khi B4 bật CC3E. */
    TIM3->CCMR2 &= ~(TIM_CCMR2_CC3S | TIM_CCMR2_IC3PSC | TIM_CCMR2_IC3F);
    TIM3->CCMR2 |= TIM_CCMR2_CC3S_0; // CC3S=01: IC3 mapped on TI3
    TIM3->CCER |= TIM_CCER_CC3P;     // CC3P=1: Bắt cạnh xuống

    /* SỬA: xóa cả fast/clear cũ. Frozen, CCR1 có hiệu lực ngay.
     * CC1E vẫn tắt nên PA6 tiếp tục phục vụ keypad. */
    TIM3->CCMR1 &= ~(TIM_CCMR1_CC1S | TIM_CCMR1_OC1M | TIM_CCMR1_OC1PE |
                     TIM_CCMR1_OC1FE | TIM_CCMR1_OC1CE);

    /* B4.1: xóa pending, đặt ưu tiên rồi mở NVIC khi handler đã sẵn sàng.
     * Chưa bật CC1IE/CC3IE khi chưa có yêu cầu đo. */
    NVIC_ClearPendingIRQ(TIM3_IRQn);
    NVIC_SetPriority(TIM3_IRQn, DHT11_TIM3_IRQ_PRIORITY);
    NVIC_EnableIRQ(TIM3_IRQn);

    capture_count = 0U;
    capture_error = DHT11_OK;
    irq_ready = true;

    TIM3->CR1 |= TIM_CR1_CEN;

    tim3_state = DHT11_TIM3_READY;
    return DHT11_OK;
}

dht11_status_t dht11_tim3_start(void)
{
    if (tim3_state == DHT11_TIM3_NOT_READY) return DHT11_NOT_READY;
    /* SỬA: cả khung đang thu hoặc chưa đọc ở B4 đều phải được giữ lại. */
    if (tim3_state != DHT11_TIM3_READY) return DHT11_BUSY;
    if (!irq_ready || !(TIM3->CR1 & TIM_CR1_CEN)) return DHT11_NOT_READY;

    /* SỬA: B4 sẽ đổi PB0 thành input khi nhận, nên chuẩn bị lại mỗi lần.
     * Chỉ che ngắt trong lúc lập lịch, không chờ 19 ms tại đây. */
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    TIM3->DIER &= ~(TIM_DIER_CC1IE | TIM_DIER_CC3IE);
    TIM3->CCER &= ~TIM_CCER_CC3E;
    prepare_data_output();
    DHT11_DATA_PORT->BRR = GPIO_BRR_BR0;
    uint16_t start_cnt = (uint16_t)TIM3->CNT;
    TIM3->CCR1 = (uint16_t)(start_cnt + DHT11_START_LOW_US);
    TIM3->SR = (uint16_t)~TIM_SR_CC1IF; /* rc_w0, không xóa cờ khác. */

    uint16_t elapsed = (uint16_t)(TIM3->CNT - start_cnt);
    if (elapsed >= DHT11_START_LOW_US) {
        /* CC1IE đã tắt. Lịch cũ không thể phát ngắt, lần sau ghi đè CCR1. */
        release_data();
        __set_PRIMASK(primask);
        return DHT11_TIMEOUT;
    }

    /* B4.1: xóa số cạnh và lỗi cũ trước khi công bố START_LOW */
    capture_count = 0U;
    capture_error = DHT11_OK;
    tim3_state = DHT11_TIM3_START_LOW;
    /* B4.2: mở CC1IE sau khi công bố trạng thái, trong cùng vùng tới hạn */
    TIM3->DIER |= TIM_DIER_CC1IE;
    __set_PRIMASK(primask);
    return DHT11_OK;
}

/* SỬA B5: hạn dự phòng dùng tick ms của ứng dụng. Kiểm tra lại trạng thái
 * khi đã khóa ngắt để không hủy khung vừa hoàn tất trước khi vào đây. */
void dht11_tim3_abort_if_busy(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (tim3_state == DHT11_TIM3_START_LOW || tim3_state == DHT11_TIM3_RECEIVING) {
        finish_capture(DHT11_TIMEOUT);
        NVIC_ClearPendingIRQ(TIM3_IRQn);
    }
    __set_PRIMASK(primask);
}

/* B4.3: duy nhất một vòng chính/task lấy kết quả. */
dht11_status_t dht11_tim3_try_read(uint8_t *temp_c, uint8_t *humidity_pct)
{
    /* SỬA: từ chối hai đầu ra trùng nhau trước khi tiêu thụ khung. */
    if (!temp_c || !humidity_pct || temp_c == humidity_pct) {
        return DHT11_INVALID_ARG;
    }

    /* SỬA: chụp trạng thái một lần. Nếu ISR vừa hoàn tất sau khi đọc
     * BUSY, vòng sau sẽ lấy kết quả. FRAME_READY và ERROR đã ngừng thu. */
    dht11_tim3_state_t state = tim3_state;
    if (state == DHT11_TIM3_ERROR) {
        dht11_status_t error = capture_error;
        tim3_state = DHT11_TIM3_READY;
        return error;
    }
    if (state == DHT11_TIM3_START_LOW || state == DHT11_TIM3_RECEIVING) {
        return DHT11_BUSY;
    }
    if (state != DHT11_TIM3_FRAME_READY) return DHT11_NOT_READY;

    /* Bộ đệm đã đóng băng. Không cần che ngắt suốt 84 byte hoặc
     * ép bỏ volatile. Giữ FRAME_READY đến khi giải mã xong. */
    uint16_t local_edges[DHT11_EDGE_COUNT];
    for (unsigned i = 0U; i < DHT11_EDGE_COUNT; ++i) {
        local_edges[i] = capture_edges[i];
    }
    dht11_status_t result = dht11_decode_capture(local_edges, capture_count,
                                                 temp_c, humidity_pct);
    tim3_state = DHT11_TIM3_READY;
    return result;
}
