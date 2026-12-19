/*
 * i2c.c
 *
 *  Created on: 9 thg 12, 2026
 *      Author: truong
 */

#include "i2c.h"
#include "clock_ms.h"       // dùng để timeout
#include "stm32f103xb.h"

#define I2C_PORT    GPIOB
#define I2C_SCL_PIN 6U
#define I2C_SDA_PIN 7U
#define I2C_MAX_ADDR 0x7FU

typedef enum {
    I2C_OK = 0,
    I2C_TIMEOUT,
    I2C_NACK,
    I2C_BUS_ERROR,
    I2C_ARBITRATION_LOST,
    I2C_OVERRUN,
    I2C_BUS_BUSY
} i2c_result_t;

// Hàm phụ trợ
static inline uint32_t critical_enter (void) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static inline void critical_exit (uint32_t primask) {
    __set_PRIMASK(primask);
}

/* SỬA: dùng chung một mốc cho cả giao dịch, kể cả repeated START.
 * Chỉ gọi từ vòng chính/task khi tick 1 ms đang chạy. */
static bool expired(uint32_t start_ms)
{
    return (uint32_t)(timebase_now_ms() - start_ms) >= I2C_TIMEOUT_MS;
}

/* SỬA: chỉ báo lỗi. Không phát STOP ở đây để tránh xử lý hai lần. */
static i2c_result_t wait_sr1(uint32_t mask, uint32_t start_ms)
{
    for (;;) {
        uint32_t sr1 = I2C1->SR1;
        if (sr1 & I2C_SR1_ARLO) return I2C_ARBITRATION_LOST;
        if (sr1 & I2C_SR1_BERR) return I2C_BUS_ERROR;
        if (sr1 & I2C_SR1_OVR) return I2C_OVERRUN;
        if (sr1 & I2C_SR1_AF) return I2C_NACK;
        if (expired(start_ms)) return I2C_TIMEOUT;
        if (sr1 & mask) return I2C_OK;
    }
}

static i2c_result_t wait_idle(uint32_t start_ms)
{
    while (I2C1->SR2 & I2C_SR2_BUSY) {
        if (expired(start_ms)) return I2C_BUS_BUSY;
    }
    return I2C_OK;
}

/* SỬA: STOP là yêu cầu. Chỉ sửa CR1 khi phần cứng đã nhả bit STOP. */
static bool wait_stop_complete(uint32_t start_ms)
{
    while (I2C1->CR1 & I2C_CR1_STOP) {
        if (expired(start_ms)) return false;
    }
    return true;
}

static void restore_receiver(void)
{
    I2C1->CR1 = (I2C1->CR1 & ~I2C_CR1_POS) | I2C_CR1_ACK;
}

/* SỬA: chỉ tầng điều phối gọi hàm này một lần. Có ngân sách riêng
 * cho phục hồi. Reset ngoại vi không thể nhả dây bị thiết bị kéo thấp. */
static void finish_error(i2c_result_t cause, bool stop_requested)
{
    uint32_t recovery_ms = timebase_now_ms();
    uint32_t sr1 = I2C1->SR1;
    uint32_t sr2 = I2C1->SR2; /* Khi hủy, cho phép xóa ADDR đang treo. */
    bool lost = cause == I2C_ARBITRATION_LOST || (sr1 & I2C_SR1_ARLO);
    if (!lost && !stop_requested && (sr2 & I2C_SR2_MSL) &&
        !(I2C1->CR1 & (I2C_CR1_START | I2C_CR1_STOP))) {
        I2C1->CR1 |= I2C_CR1_STOP;
    }

    I2C1->SR1 &= ~(I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO | I2C_SR1_OVR);
    if (!wait_stop_complete(recovery_ms) || (I2C1->CR1 & I2C_CR1_START) ||
        (!lost && wait_idle(recovery_ms) != I2C_OK) ||
        cause == I2C_TIMEOUT || cause == I2C_BUS_ERROR || cause == I2C_OVERRUN) {
        i2c_init(); /* Một lần, bỏ dữ liệu dở. Lần sau vẫn kiểm tra BUSY. */
        return;
    }
    restore_receiver();
}

/* SỬA: đọc SR1 rồi SR2 đúng một lần cho mỗi pha địa chỉ. */
static void clear_addr(void)
{
    (void)I2C1->SR1;
    (void)I2C1->SR2;
}

/* START đã phát và SB đã lên. POS/ACK được chuẩn bị trước khi gửi địa chỉ. */
static i2c_result_t receive_bytes(uint8_t addr, uint8_t *data, uint16_t len,
                                  uint32_t start_ms, bool *stop_requested)
{
    uint32_t primask;
    if (len == 2U) I2C1->CR1 |= I2C_CR1_POS;
    I2C1->DR = ((uint32_t)addr << 1U) | 1U;
    i2c_result_t res = wait_sr1(I2C_SR1_ADDR, start_ms);
    if (res != I2C_OK) return res;

    if (len == 1U) {
        /* SỬA: trước đây đọc SR1 hai lần nên ADDR không được xóa. */
        I2C1->CR1 &= ~I2C_CR1_ACK;
        primask = critical_enter();
        clear_addr();
        I2C1->CR1 |= I2C_CR1_STOP;
        critical_exit(primask);
        *stop_requested = true;
    } else if (len == 2U) {
        /* BH1750: POS dời NACK sang byte thứ hai. AN2824, hình 2. */
        primask = critical_enter();
        clear_addr();
        I2C1->CR1 &= ~I2C_CR1_ACK;
        critical_exit(primask);
        res = wait_sr1(I2C_SR1_BTF, start_ms);
        if (res != I2C_OK) return res;

        /* ES096: không để ISR chen giữa STOP và lần đọc đầu. */
        primask = critical_enter();
        I2C1->CR1 |= I2C_CR1_STOP;
        data[0] = (uint8_t)I2C1->DR;
        critical_exit(primask);
        data[1] = (uint8_t)I2C1->DR;
        *stop_requested = true;
        return I2C_OK;
    } else {
        clear_addr();
        for (uint16_t i = 0U; i < len - 3U; ++i) {
            res = wait_sr1(I2C_SR1_RXNE, start_ms);
            if (res != I2C_OK) return res;
            data[i] = (uint8_t)I2C1->DR;
        }
        /* SỬA: còn 3 byte, chỉ chờ BTF một lần. Đọc N-2 để byte
         * cuối bắt đầu vào thanh ghi dịch, rồi STOP và đọc N-1. */
        res = wait_sr1(I2C_SR1_BTF, start_ms);
        if (res != I2C_OK) return res;
        primask = critical_enter();
        I2C1->CR1 &= ~I2C_CR1_ACK;
        data[len - 3U] = (uint8_t)I2C1->DR;
        I2C1->CR1 |= I2C_CR1_STOP;
        data[len - 2U] = (uint8_t)I2C1->DR;
        critical_exit(primask);
        *stop_requested = true;
    }

    /* SỬA: chỉ còn một byte nên chờ RXNE. Không chờ khi đang che ngắt. */
    res = wait_sr1(I2C_SR1_RXNE, start_ms);
    if (res == I2C_OK) data[len - 1U] = (uint8_t)I2C1->DR;
    return res;
}

void i2c_init (void)
{
    // Cấp clock cho GPIOB và I2C
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
    (void)RCC->APB2ENR;
    (void)RCC->APB1ENR;

    /* SỬA: BH1750 dùng I2C1 PB6/PB7 (CRL), giữ PB0/PB1 và PB8 servo.
     * I2C2 PB10/PB11 dành cho màn hình; không remap I2C1 sang PB8/PB9. */
    /* Phục hồi I2C có thể trùng ISR TIM3 đổi PB0 trong cùng CRL. */
    const uint32_t saved_mask = critical_enter();
    uint32_t crl = I2C_PORT->CRL;
    crl &= ~(GPIO_CRL_MODE6 | GPIO_CRL_CNF6 | GPIO_CRL_MODE7 | GPIO_CRL_CNF7);
    crl |= GPIO_CRL_MODE6_1 | GPIO_CRL_CNF6_1 | GPIO_CRL_CNF6_0;
    crl |= GPIO_CRL_MODE7_1 | GPIO_CRL_CNF7_1 | GPIO_CRL_CNF7_0;
    I2C_PORT->CRL = crl; // AF open-drain 2 MHz.
    critical_exit(saved_mask);

    // Reset I2C, xóa trạng thái cũ
    RCC->APB1RSTR |= RCC_APB1RSTR_I2C1RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_I2C1RST;

    // Cấu hình I2C
    // tắt PE trước khi cấu hình
    I2C1->CR1 &= ~I2C_CR1_PE;

    // PCLK1 = 8MHz (theo HSI). FREQ = 8 (tính bằng MHz)
    I2C1->CR2 = (I2C1->CR2 & ~I2C_CR2_FREQ) | 8U;

    // SỬA: trường chia clock là CCR, không phải FREQ.
    // Standard mode 100kHz: CCR = 8MHz / (2 * 100kHz) = 40
    I2C1->CCR = (I2C1->CCR & ~I2C_CCR_CCR) |40U;
    I2C1->CCR &= ~I2C_CCR_FS;       // Standard mode

    // TRISE = FREQ + 1 = 9
    I2C1->TRISE = 9U;

    // SỬA: bật ngoại vi trước, sau đó chuẩn bị ACK cho lần nhận.
    I2C1->CR1 = I2C_CR1_PE;
    restore_receiver();

}

/* SỬA: cả bốn API dùng I2C1 và cùng đường xử lý lỗi.
 * tx chứa lệnh hoặc địa chỉ thanh ghi. rx_len > 0 yêu cầu pha đọc. */
static bool transfer(uint8_t addr, const uint8_t *tx, uint8_t tx_len,
                     uint8_t *rx, uint16_t rx_len)
{
    if (addr > I2C_MAX_ADDR || (rx_len && !rx)) return false;
    if (!tx_len && !rx_len) return true;

    uint32_t start_ms = timebase_now_ms();
    bool stop_requested = false;
    /* BUSY trước START: chưa sở hữu bus nên không được phát STOP. */
    i2c_result_t res = wait_idle(start_ms);
    if (res != I2C_OK) return false;

    I2C1->CR1 |= I2C_CR1_START;
    res = wait_sr1(I2C_SR1_SB, start_ms);
    if (res != I2C_OK) goto fail;

    if (tx_len) {
        I2C1->DR = (uint32_t)addr << 1U;
        res = wait_sr1(I2C_SR1_ADDR, start_ms);
        if (res != I2C_OK) goto fail;
        clear_addr();
        for (uint8_t i = 0U; i < tx_len; ++i) {
            res = wait_sr1(I2C_SR1_TXE, start_ms);
            if (res != I2C_OK) goto fail;
            I2C1->DR = tx[i];
        }
        res = wait_sr1(I2C_SR1_BTF, start_ms);
        if (res != I2C_OK) goto fail;
        if (rx_len) {
            /* Đọc thanh ghi: repeated START khi chính ta đang giữ bus. */
            I2C1->CR1 |= I2C_CR1_START;
            res = wait_sr1(I2C_SR1_SB, start_ms);
            if (res != I2C_OK) goto fail;
        }
    }

    if (rx_len) {
        res = receive_bytes(addr, rx, rx_len, start_ms, &stop_requested);
        if (res != I2C_OK) goto fail;
    } else {
        I2C1->CR1 |= I2C_CR1_STOP;
        stop_requested = true;
    }
    if (!wait_stop_complete(start_ms)) {
        res = I2C_TIMEOUT;
        goto fail;
    }
    restore_receiver();
    return true;

fail:
    finish_error(res, stop_requested);
    return false;
}

bool i2c_write(uint8_t addr, uint8_t reg, uint8_t data)
{
    const uint8_t tx[] = {reg, data};
    return transfer(addr, tx, sizeof tx, 0, 0U);
}

bool i2c_send_command(uint8_t addr, uint8_t command)
{
    return transfer(addr, &command, 1U, 0, 0U);
}

bool i2c_read(uint8_t addr, uint8_t reg, uint8_t *data, uint16_t len)
{
    if (!len) return true;
    return transfer(addr, &reg, 1U, data, len);
}

bool i2c_read_direct(uint8_t addr, uint8_t *data, uint16_t len)
{
    return transfer(addr, 0, 0U, data, len);
}

bool i2c_write_register_bytes(uint8_t addr, uint8_t reg, const uint8_t *data, uint8_t len)
{
    uint8_t tx[10]={reg};
    if (!data || !len || len>=sizeof tx) return false;
    for (uint8_t i=0;i<len;i++) tx[i+1]=data[i];
    return transfer(addr,tx,len+1U,0,0);
}
