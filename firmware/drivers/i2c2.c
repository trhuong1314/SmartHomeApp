/** @file i2c2.c
 * @brief I2C2 độc lập với BH1750. Giới hạn thời gian cho cả giao dịch.
 */
#include "i2c2.h"
#include "clock_ms.h"
#include "stm32f103xb.h"

#define BUS_HZ 100000U
#define MHZ 1000000U
#define TRANSFER_MS 3U
#define I2C2_BURST_MAX 17U /* Tối đa 1 byte điều khiển + 16 byte dữ liệu OLED. */
#define PINS (GPIO_CRH_MODE10 | GPIO_CRH_CNF10 | GPIO_CRH_MODE11 | GPIO_CRH_CNF11)
#define AF_OD (GPIO_CRH_MODE10_1 | GPIO_CRH_CNF10 | GPIO_CRH_MODE11_1 | GPIO_CRH_CNF11)
static uint32_t clock_hz;

static void reset_bus(void)
{
    /* I2C1 có thể phục hồi ở task khác, dùng chung thanh ghi reset. */
    const uint32_t saved = __get_PRIMASK();
    __disable_irq();
    RCC->APB1RSTR |= RCC_APB1RSTR_I2C2RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_I2C2RST;
    __set_PRIMASK(saved);
    I2C2->CR1 = 0U;
    I2C2->CR2 = clock_hz / MHZ;
    I2C2->CCR = clock_hz / (2U * BUS_HZ);
    I2C2->TRISE = clock_hz / MHZ + 1U;
    I2C2->OAR1 = 1U << 14; /* Bit 14 phải giữ 1 trên STM32F1. */
    I2C2->CR1 = I2C_CR1_PE;
}

i2c2_result_t i2c2_init(uint32_t pclk_hz)
{
    if (pclk_hz < 2U * MHZ || pclk_hz > 36U * MHZ || pclk_hz % MHZ) {
        return I2C2_INVALID;
    }
    clock_hz = pclk_hz;
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C2EN;
    (void)RCC->APB1ENR;
    GPIOB->CRH = (GPIOB->CRH & ~PINS) | AF_OD;
    reset_bus();
    return I2C2_OK;
}

static i2c2_result_t wait_flag(uint32_t mask, uint32_t start)
{
    for (;;) {
        const uint32_t sr = I2C2->SR1;
        if (sr & I2C_SR1_ARLO) return I2C2_LOST;
        if (sr & (I2C_SR1_BERR | I2C_SR1_OVR)) return I2C2_BUS_ERROR;
        if (sr & I2C_SR1_AF) return I2C2_NACK;
        if (timebase_now_ms() - start >= TRANSFER_MS) return I2C2_TIMEOUT;
        if (sr & mask) return I2C2_OK;
    }
}

i2c2_result_t i2c2_write(uint8_t addr, const uint8_t *data, uint8_t len)
{
    if (!clock_hz || addr > 0x7FU || (len && !data) || len > I2C2_BURST_MAX)
        return I2C2_INVALID;
    const uint32_t start = timebase_now_ms();
    while (I2C2->SR2 & I2C_SR2_BUSY) {
        if (timebase_now_ms() - start >= TRANSFER_MS) {
            reset_bus();
            return I2C2_BUSY;
        }
    }
    I2C2->CR1 |= I2C_CR1_START;
    i2c2_result_t r = wait_flag(I2C_SR1_SB, start);
    if (r == I2C2_OK) {
        I2C2->DR = (uint32_t)addr << 1U;
        r = wait_flag(I2C_SR1_ADDR, start);
        if (r == I2C2_OK) {
            (void)I2C2->SR2; /* Sau SR1, xóa ADDR. */
            for (unsigned i = 0; i < len; ++i) {
                r = wait_flag(I2C_SR1_TXE, start);
                if (r != I2C2_OK) break;
                I2C2->DR = data[i];
            }
            if (r == I2C2_OK && len) r = wait_flag(I2C_SR1_BTF, start);
        }
    }
    /* Không phát STOP sau khi mất quyền master. */
    if (r != I2C2_LOST && (I2C2->SR2 & I2C_SR2_MSL) &&
        !(I2C2->CR1 & I2C_CR1_START)) {
        I2C2->CR1 |= I2C_CR1_STOP;
        if (r == I2C2_NACK) I2C2->SR1 &= ~I2C_SR1_AF;
        while (I2C2->CR1 & I2C_CR1_STOP) {
            if (timebase_now_ms() - start >= TRANSFER_MS) {
                r = I2C2_TIMEOUT;
                break;
            }
        }
    }
    if (r != I2C2_OK) reset_bus();
    return r;
}