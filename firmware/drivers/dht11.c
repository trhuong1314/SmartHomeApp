/*
 * dht11.c
 *
 *  Created on: 9 thg 12, 2026
 *      Author: truong
 */

#include "dht11.h"
#include "timebase_us.h"
#include "clock_ms.h"
#include "stm32f103xb.h"

#define DHT_PORT    GPIOB /* SỬA: PB0/CN8.1, không dùng chung PA4 với keypad. */
#define DHT_PIN     0U

#define DHT_START_US         19000U
#define DHT_START_LIMIT_MS   22U
#define DHT_EDGE_US          100U
#define DHT_EDGE_LIMIT_MS    2U
#define DHT_ONE_THRESHOLD_US 40U

/* SỬA: mốc thô là chu kỳ. Đổi hiệu thành µs sau khi trừ qua biên.
 * Tick ms độc lập giới hạn vòng chờ nếu DWT đứng sau init. */
static bool wait_level(bool high)
{
    uint32_t start_ms = timebase_now_ms();
    uint32_t start_cycles = timebase_cycles_now();
    while (((DHT_PORT->IDR & (1U << DHT_PIN)) != 0U) != high) {
        if (timebase_us_elapsed(start_cycles, timebase_cycles_now()) >= DHT_EDGE_US ||
            (uint32_t)(timebase_now_ms() - start_ms) >= DHT_EDGE_LIMIT_MS) {
            return false;
        }
    }
    return true;
}

void dht11_init (void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    (void)RCC->APB2ENR;

    /* SỬA: nạp mức nhả trước khi đặt PB0 open-drain 2 MHz.
     * Điện trở ngoài kéo DATA lên. Chỉ sửa 4 bit của PB0. */
    DHT_PORT->BSRR = 1U << DHT_PIN;
    uint32_t crl = DHT_PORT->CRL;
    crl &= ~(GPIO_CRL_MODE0 | GPIO_CRL_CNF0);
    DHT_PORT->CRL = crl | GPIO_CRL_MODE0_1 | GPIO_CRL_CNF0_0;
}

bool dht11_read (uint8_t *out_temp, uint8_t *out_humi)
{
    /* SỬA: kiểm tra con trỏ; mỗi kết quả chỉ ghi một byte như API. */
    if (out_temp == 0 || out_humi == 0) return false;
    uint8_t data[5] = {0};

    /* SỬA: giữ thấp 19 ms để có biên so với yêu cầu 18 ms.
     * Nhả dây cả khi timeout, không đẩy cao trong lúc cảm biến trả lời. */
    DHT_PORT->BRR = 1U << DHT_PIN;
    uint32_t start_ms = timebase_now_ms();
    uint32_t start_cycles = timebase_cycles_now();
    while (timebase_us_elapsed(start_cycles, timebase_cycles_now()) < DHT_START_US) {
        if ((uint32_t)(timebase_now_ms() - start_ms) >= DHT_START_LIMIT_MS) {
            DHT_PORT->BSRR = 1U << DHT_PIN;
            return false;
        }
    }

    DHT_PORT->BSRR = 1U << DHT_PIN;
    /* PB0 open-drain đã nhả vẫn đọc được IDR. Chờ lên thật trước
     * khi nhận cạnh xuống phản hồi, tránh nhầm mức thấp của START. */
    if (!wait_level(true) || !wait_level(false) ||
        !wait_level(true) || !wait_level(false)) return false;

    // Đọc 40 bit (5 bytes)
    for (int i = 0; i < 40; i++)
    {
        if (!wait_level(true)) return false;        // chờ kết thúc xung thấp 50us

        // đo độ dài xung cao
        // 26-28us: bit 0
        // 70us: bit 1
        uint32_t high_start_cycles = timebase_cycles_now();
        if (!wait_level(false)) return false;       // chờ kết thúc xung cao
        uint32_t high_us = timebase_us_elapsed(high_start_cycles, timebase_cycles_now());

        data[i/8] <<= 1;        // dịch trái để chuẩn bị ghi bit mới (gửi msb trước)
        if (high_us > DHT_ONE_THRESHOLD_US) {
            // Nếu xung cao > 40us thì là bit 1
            data[i/8] |= 1;
        }
    }

    // Kiểm tra checksum
    uint8_t checksum = data[0] + data[1] + data[2] + data[3];
    if (checksum != data[4]) return false;      // dữ liệu lỗi

    *out_humi = data[0];        // phần nguyên độ ẩm
    *out_temp = data[2];        // phần nguyên nhiệt độ

    return true;
}
