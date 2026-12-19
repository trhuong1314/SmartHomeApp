/** @file gas_alarm.h
 * @brief Module đánh giá cảnh báo gas với hai ngưỡng (hysteresis) và quản lý chất lượng dữ liệu.
 */

#ifndef MODULES_GAS_ALARM_H_
#define MODULES_GAS_ALARM_H_

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    GAS_TICK = 0,   /* Không có mẫu mới, chỉ cập nhật thời gian */
    GAS_SAMPLE,     /* Có mẫu ADC hợp lệ */
    GAS_ERROR       /* Lỗi đo (ADC timeout hoặc mẫu không hợp lệ) */
} gas_event_t;

typedef enum {
    GAS_SENSOR_WARMUP = 0,  /* Đang làm nóng cảm biến */
    GAS_SENSOR_WAIT_SAMPLE, /* Hết warmup, chờ mẫu đầu tiên */
    GAS_SENSOR_READY,       /* Có mẫu ADC còn hạn sau warmup */
    GAS_SENSOR_FAULT        /* Mất mẫu quá hạn hoặc lỗi đo */
} gas_sensor_state_t;

typedef enum {
    GAS_STATE_NORMAL = 0,   /* Chưa báo động, cần xem thêm sensor_state */
    GAS_STATE_WARNING,      /* Vượt high_raw, đang xác nhận tăng */
    GAS_STATE_ALARM,        /* Đã xác nhận báo động */
    GAS_STATE_CLEAR_PENDING,/* Bằng hoặc dưới low_raw, đang xác nhận hạ */
    GAS_STATE_INVALID       /* Lỗi tham số hoặc chưa khởi tạo */
} gas_state_t;

typedef struct {
    uint16_t high_raw;      /* Ngưỡng cao bắt đầu xét báo động (0..4095) */
    uint16_t low_raw;       /* Ngưỡng thấp bắt đầu xét hạ báo động (< high_raw) */

    uint32_t warmup_ms;     /* Thời gian làm nóng cảm biến (có thể 0) */
    uint32_t max_gap_ms;    /* Hết hạn khi tuổi mẫu >= mốc này, phải lớn hơn chu kỳ đo */
    uint32_t trigger_ms;    /* Thời gian xác nhận tăng (phải > 0) */
    uint32_t clear_ms;      /* Thời gian xác nhận giảm (phải > 0) */
} gas_config_t;

typedef struct {
    gas_config_t config;

    gas_sensor_state_t sensor_state;
    gas_state_t current_state;

    uint32_t warmup_start_ms; /* Mốc bắt đầu làm nóng */
    uint32_t last_sample_ms;  /* Mốc nhận mẫu hợp lệ gần nhất */
    uint32_t state_change_ms; /* Mốc bắt đầu xác nhận chuyển trạng thái */
    bool warmup_pending;      /* Độc lập với FAULT của ADC */
    bool has_sample;          /* Có mẫu còn hạn sau warmup */
    bool initialized;         /* Context đã khởi tạo thành công chưa */
} gas_alarm_t;

typedef struct {
    gas_sensor_state_t sensor_state;
    gas_state_t alarm_state;
    bool sample_valid;        /* Mẫu gần nhất có hợp lệ và còn trong hạn không */
} gas_status_t;

/**
 * @brief Khởi tạo module với cấu hình đầy đủ.
 * @param ctx Context quản lý trạng thái.
 * @param cfg Cấu hình ngưỡng và thời gian; phải hợp lệ.
 * @param now_ms Mốc thời gian hiện tại (ms).
 * @return true nếu khởi tạo thành công; false nếu ctx NULL, cfg NULL/sai.
 * @note Nếu ctx đã từng init thành công mà gọi lại với cfg sai/NULL,
 *       context bị vô hiệu hóa (FAULT/INVALID) để không chạy tiếp cấu hình cũ.
 */
bool gas_alarm_init_config(gas_alarm_t *ctx, const gas_config_t *cfg, uint32_t now_ms);

/**
 * @brief Cập nhật module theo sự kiện (mẫu mới, tick hoặc lỗi).
 * @param ctx Context đã khởi tạo.
 * @param event Loại sự kiện (GAS_TICK, GAS_SAMPLE, GAS_ERROR).
 * @param raw Giá trị ADC thô (chỉ dùng khi event == GAS_SAMPLE).
 * @param now_ms Mốc thời gian hiện tại (ms), dùng hiệu unsigned.
 * @return Trạng thái sau xử lý. ALARM và CLEAR_PENDING đều giữ yêu cầu báo.
 * @note Chỉ một nơi gọi. TICK kiểm tra hạn nhưng không xác nhận ngưỡng.
 *       Thiếu mẫu từ lúc hết warmup cũng có hạn max_gap_ms. Mẫu mới
 *       sau gián đoạn bắt đầu chuỗi mới. Mốc giờ tăng theo modulo 2^32.
 */
gas_status_t gas_alarm_step(gas_alarm_t *ctx, gas_event_t event,
                            uint16_t raw, uint32_t now_ms);

#endif /* MODULES_GAS_ALARM_H_ */
