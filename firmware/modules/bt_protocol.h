/** @file bt_protocol.h
 * @brief Khung ASCII kết thúc bằng LF. Một context cho mỗi luồng nhận.
 */
#ifndef BT_PROTOCOL_H
#define BT_PROTOCOL_H
#include <stdbool.h>
#include <stdint.h>

#define BT_LINE_MAX 24U
#define BT_FRAME_SIZE 128U
#define BT_TIMEOUT_MS 250U

typedef enum {
    BT_NONE, BT_BAD, BT_STATUS, BT_LOCK_CLOSE, BT_LOCK_OPEN,
    BT_FAN_ON, BT_FAN_OFF, BT_ALARM_OFF, BT_ESTOP,
    BT_CAL, BT_SET_CLOSED, BT_SET_OPEN, BT_JOG_UP, BT_JOG_DOWN, BT_OPEN, BT_CLOSE, BT_STOP, BT_AUTO, BT_MANUAL, BT_COUNT
} bt_command_t;

typedef struct {
    char line[BT_LINE_MAX + 1U];
    uint8_t used;
    bool discard, cr;
    uint32_t last_ms;
} bt_parser_t;

typedef struct {
    char bytes[BT_FRAME_SIZE];
    uint8_t len;
} bt_frame_t;

typedef struct {
    bool dht_valid, lux_valid, gas_valid, alarm, position_known, automatic;
    uint8_t temp, humidity, percent;
    uint16_t lux, gas_raw;
    const char *lock, *curtain;
} bt_status_t;

/** @brief Bỏ đến hết dòng sau lỗi RX, tránh ghép đuôi thành lệnh khác. */
void bt_desync(bt_parser_t *parser);
/** @brief Nạp một byte. BT_NONE khi dòng chưa hoàn tất hoặc rỗng. */
bt_command_t bt_feed(bt_parser_t *parser, uint8_t byte, uint32_t now_ms);
/** @brief Hủy dòng dở nếu quá hạn, kể cả khi không có byte tiếp theo. */
void bt_expire(bt_parser_t *parser, uint32_t now_ms);
/** @brief Tạo ACK nếu error bằng NULL, ngược lại tạo NACK với mã nội bộ. */
void bt_reply(bt_frame_t *out, bt_command_t cmd, const char *error);
/** @brief Ghi STATUS từ một bản chụp. len bằng 0 nếu vượt bộ đệm. */
void bt_status_frame(bt_frame_t *out, const bt_status_t *s);
/** @brief Cảnh báo gas, không tự quy đổi mẫu ADC thành ppm. */
void bt_alert(bt_frame_t *out);
#endif
