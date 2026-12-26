/** @file app.h
 * @brief Giao diện nội bộ của vòng chính. Mỗi hàm init chỉ gọi một lần lúc boot.
 * Các hàm poll chạy tuần tự ở main, không gọi trong ISR.
 */
#ifndef APP_BAREMETAL_APP_H
#define APP_BAREMETAL_APP_H

#include <stdbool.h>
#include <stdint.h>
#include "curtain_control.h"
#include "bt_protocol.h"

/** @brief Các nguồn chỉ cập nhật trường mình sở hữu trong bản chụp Bluetooth. */
void app_environment_status(bt_status_t *out, uint32_t now_ms);
/** @brief Đọc ADC còn hạn và trạng thái cảnh báo đã chốt. */
void app_gas_status(bt_status_t *out, uint32_t now_ms);
/** @brief Trả trạng thái cảnh báo cho đường phát sự kiện. */
bool app_gas_alarm_active(void);
/** @brief Đọc trạng thái và vị trí rèm khi có gốc. */
void app_curtain_status(bt_status_t *out);
/** @brief Thực hiện ngay trong vòng chính, trả true nếu chấp nhận lệnh. */
bool app_curtain_execute(curtain_command_t command);
/** @brief Lệnh cửa từ app. RTOS gọi khi đang giữ control_lock. */
bool app_door_open(void);
bool app_door_close(void);
/** @brief Trạng thái lệnh servo, không có cảm biến chốt. */
const char *app_door_status(void);

/** @brief Chạy đúng một lượt công việc của vòng chính. */
void app_run_once(void);
/** @brief Chuẩn bị OLED 0.96" (SSD1306) ở CN9, PCLK1 tính theo Hz. */
void app_display_init(uint32_t pclk_hz);
/** @brief Tiến tối đa một giao dịch nếu lịch ADC cho phép. */
void app_display_poll(bool allow_bus);

/** @brief Cấu hình USART1 và đặt mốc gửi, lấy thống kê. */
void app_uart_init(uint32_t pclk2_hz);
/** @brief Xử lý RX có giới hạn, thử gửi và cập nhật thống kê. */
void app_uart_poll(void);

/** @brief Đặt mốc cho LED đã khởi tạo. */
void app_local_init(void);
/** @brief Khởi tạo TIM2 và chờ xác nhận mốc thủ công. */
void app_curtain_init(uint32_t timer_hz);
/** @brief Nhận một lệnh từ vòng chính. STOP có thể thay lệnh đang chờ. */
bool app_curtain_request(curtain_command_t command);
/** @brief Lấy độ sáng còn hạn từ BH1750 tại thời điểm now_ms. */
bool app_light_read(uint32_t now_ms, uint16_t *lux);
/** @brief Theo dõi số bước còn lại, timeout và chế độ tự động. */
void app_curtain_poll(void);
/** @brief Đảo LED báo vòng chính còn chạy. */
void app_led_poll(void);

/** @brief Đưa tải về mức tắt và bắt đầu khởi tạo ADC. */
void app_gas_init(uint32_t pclk2_hz);
/** @brief Tiến một bước ADC và cập nhật báo động, kể cả khi chưa có mẫu. */
void app_gas_poll(void);
/** @brief Trả về true khi cần tránh giao dịch dài trong lúc hiệu chuẩn hoặc đo. */
bool app_gas_adc_pending(void);

/** @brief Khởi tạo PWM trước khi ra lệnh khóa. */
void app_door_init(uint32_t timer_hz);
/** @brief Quét tối đa một hàng, duy trì đồng hồ tự khóa. */
void app_door_poll(void);
#if 0 /* API RFID giữ lại khi khôi phục đầu đọc. */
void app_door_scan(void); /* Bare-metal: đọc thẻ rồi áp dụng ngay. */
void app_door_reader_poll(void); /* Chỉ luồng sở hữu I2C1 được gọi. */
bool app_door_card_pending(void); /* Cùng luồng đọc thẻ. */
void app_door_apply_card(void); /* RTOS: gọi khi đang giữ control_lock. */
#endif

/** @brief Chuẩn bị TIM3 cho DHT11. */
void app_dht_init(uint32_t timer_hz);
/** @brief Thu kết quả hoặc hủy phép đo quá hạn, bắt đầu khi đến lịch. */
void app_dht_poll(void);
/** @brief Khởi tạo I2C1 và BH1750. */
void app_light_init(void);
/** @brief Kiểm tra tuổi mẫu ngay cả khi allow_i2c bằng false. */
void app_light_poll(bool allow_i2c);

#endif
