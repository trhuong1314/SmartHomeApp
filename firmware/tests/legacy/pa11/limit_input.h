/** @file limit_input.h
 * @brief Lọc tiếp điểm dưới bằng các mẫu có mốc thời gian, không phụ thuộc GPIO.
 */
#ifndef MODULES_LIMIT_INPUT_H
#define MODULES_LIMIT_INPUT_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LIMIT_UNKNOWN = 0,  /**< Chưa đủ mẫu, đang dội hoặc mất lịch. */
    LIMIT_RELEASED,     /**< Tiếp điểm hở ổn định. */
    LIMIT_ACTIVE,       /**< Tiếp điểm đóng ổn định. */
    LIMIT_INVALID       /**< Context không hợp lệ. */
} limit_state_t;

typedef struct {
    bool initialized;
    bool candidate_active;
    uint32_t candidate_since_ms;
    uint32_t last_sample_ms;
    limit_state_t state;
} limit_input_t;

/** @brief Bắt đầu theo dõi từ mẫu thật đầu tiên, chưa xác nhận vị trí.
 * @return false khi ctx là NULL. Context phải được khởi tạo trước khi cập nhật.
 */
bool limit_input_init(limit_input_t *ctx, bool raw_active, uint32_t now_ms);

/** @brief Đưa một mẫu thật vào bộ lọc. Mốc ms dùng cùng nguồn với init.
 * @return Trạng thái hiện tại, không phải sự kiện chỉ xuất hiện một lần.
 * @note Cần 20 ms cùng mức, khoảng cách hai mẫu tối đa 10 ms.
 */
limit_state_t limit_input_update(limit_input_t *ctx, bool raw_active, uint32_t now_ms);

/** @brief Kiểm tra quyền đi xuống tại thời điểm now_ms, từ vòng chính.
 * @return true nếu thô đang cao, chưa xác nhận nhả, lỗi hoặc mẫu đã cũ.
 */
bool limit_input_blocks_down(const limit_input_t *ctx, bool raw_active, uint32_t now_ms);

#endif
