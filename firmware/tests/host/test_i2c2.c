/* RAM giả kiểm tra cấu hình và các nhánh lỗi, không mô phỏng điện. */
#include <assert.h>
#include <stdbool.h>
#include "stm32f103xb.h"
static I2C_TypeDef bus;
static GPIO_TypeDef port;
static RCC_TypeDef clocks;
#undef I2C2
#undef GPIOB
#undef RCC
#define I2C2 (&bus)
#define GPIOB (&port)
#define RCC (&clocks)
static uint32_t mask;
#define __get_PRIMASK() mask
#define __disable_irq() (mask = 1U)
#define __set_PRIMASK(x) (mask = (x))
#include "../../drivers/i2c2.c"

static uint32_t now = UINT32_MAX - 1U;
static unsigned reads;
static bool respond;

uint32_t timebase_now_ms(void)
{
    if (++reads % 16U == 0U) ++now;
    if (respond && (bus.CR1 & I2C_CR1_START)) {
        bus.CR1 &= ~I2C_CR1_START;
        bus.SR1 = I2C_SR1_SB | I2C_SR1_ADDR | I2C_SR1_TXE | I2C_SR1_BTF;
        bus.SR2 = I2C_SR2_MSL;
    }
    if (respond && (bus.CR1 & I2C_CR1_STOP)) {
        bus.CR1 &= ~I2C_CR1_STOP;
        bus.SR2 = 0;
    }
    return now;
}

int main(void)
{
    port.CRH = 0x12345678U;
    clocks.APB1ENR = RCC_APB1ENR_I2C1EN;
    assert(i2c2_init(1500000U) == I2C2_INVALID);
    assert(i2c2_init(8000000U) == I2C2_OK);
    assert(bus.CR2 == 8U && bus.CCR == 40U && bus.TRISE == 9U);
    assert(port.CRH == 0x1234EE78U);
    assert(clocks.APB1ENR == (RCC_APB1ENR_I2C1EN | RCC_APB1ENR_I2C2EN));
    assert(i2c2_write(128U,0,0) == I2C2_INVALID);
    assert(i2c2_write(39U,0,1) == I2C2_INVALID);
    bus.SR2 = I2C_SR2_BUSY;
    assert(i2c2_write(39U,0,0) == I2C2_BUSY);
    bus.SR2 = 0;
    assert(i2c2_write(39U,0,0) == I2C2_TIMEOUT);
    bus.SR1 = I2C_SR1_AF;
    assert(i2c2_write(39U,0,0) == I2C2_NACK);
    bus.SR1 = I2C_SR1_ARLO;
    assert(i2c2_write(39U,0,0) == I2C2_LOST);
    bus.SR1 = I2C_SR1_BERR;
    assert(i2c2_write(39U,0,0) == I2C2_BUS_ERROR);
    bus.SR1 = 0;
    respond = true;
    assert(i2c2_write(39U,0,0) == I2C2_OK && bus.DR == 78U);
    assert(i2c2_write(39U,(uint8_t[]){8,12,8},3) == I2C2_OK && bus.DR == 8U);
    return 0;
}
