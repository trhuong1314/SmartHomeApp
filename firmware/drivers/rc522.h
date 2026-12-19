#pragma once
#include <stdint.h>
typedef struct { uint8_t length, bytes[10]; } rc522_uid_t;
typedef enum { RC522_PENDING, RC522_EMPTY, RC522_TAG, RC522_ERROR } rc522_result_t;
/* I2C1 đã khởi tạo. Mỗi lần gọi thực hiện tối đa một giao dịch I2C. */
rc522_result_t rc522_poll(uint32_t now, rc522_uid_t *uid);
