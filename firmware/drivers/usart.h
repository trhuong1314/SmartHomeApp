/** @file usart.h
 * @brief API cấu hình và gửi/nhận byte không chặn qua USART1 (ngắt + ring buffer).
 */
#ifndef USART_H_
#define USART_H_

#include <stdint.h>
#include <stdbool.h>

/* API dành cho một luồng main/task sở hữu cổng, không gọi từ ISR khác.
 * Driver không dùng API FreeRTOS; vùng tới hạn phải luôn ngắn. */

typedef enum {
    USART_OK = 0,
    USART_BUSY,
    USART_INVALID_ARGUMENT,
    USART_NOT_READY,
    USART_NO_DATA,
    USART_RX_ERROR
} usart_status_t;

/** @brief Thống kê tích lũy; các bộ đếm uint32_t có thể quay vòng. */
typedef struct {
	uint32_t rx_bytes_enqueued;		// byte hợp lệ đã vào rx_buffer
	uint32_t rx_dropped_full;		// byte bỏ vì rx_buffer đầy
	uint32_t rx_dropped_fault;		// byte có RXNE bị bỏ vì lỗi; không gồm byte flush trong RAM
	uint32_t rx_ore_count;			// số lần quan sát ORE
	uint32_t rx_fe_count;			// số lần quan sát FE
	uint32_t rx_ne_count;			// số lần quan sát NE
	uint32_t rx_pe_count;			// số lần quan sát PE
	uint32_t tx_bytes_written;		// byte đã ghi vào TDR (chưa chắc đã ra dây)
	uint32_t tx_queue_full;			// số lần enqueue thất bại vì đầy
} usart_stats_t;

/**
 * @brief Cấu hình USART1 TX/RX, 8 bit dữ liệu, không parity, 1 stop bit, bật ngắt RX, ring buffer tĩnh
 * @param pclk2_hz Clock APB2 thực tế, đơn vị Hz; không tự coi là HCLK.
 * @param baud_rate Tốc độ truyền mong muốn, đơn vị bit/s.
 * @return USART_OK khi thành công hoặc USART_INVALID_ARGUMENT khi cấu hình baud không hợp lệ.
 * @note Gọi một lần trước khi gửi/nhận; dùng chung cho non-RTOS và RTOS.
 * @note Tham số không hợp lệ không thay đổi cấu hình trước đó. Không init lại khi đang truyền/nhận.
 * @note Mapping mặc định PA9/PA10; không dùng đồng thời cấu hình remap USART1.
 */
usart_status_t usart1_init(uint32_t pclk2_hz, uint32_t baud_rate);

/**
 * @brief Sao chép một byte vào queue TX, ISR sẽ ghi ra DR
 * @return USART_OK đã enqueue, USART_BUSY queue đầy (chưa nhận byte), USART_NOT_READY chưa init
 * @note OK chỉ nghĩa là đã vào RAM, không phải đã ra dây.
 * @note Dùng usart1_tx_is_idle() để kiểm tra hoàn tất trên dây.
 */
usart_status_t usart1_try_send_byte(uint8_t byte);

/**
 * @brief Lấy một byte từ queue RX (do ISR đã đẩy vào)
 * @param out_byte Nơi chứa byte nhận. Chỉ ghi khi trả về USART_OK.
 * @retval USART_OK Đã đọc một byte.
 * @retval USART_NO_DATA queue rỗng.
 * @retval USART_RX_ERROR Có lỗi RX đang chờ, queue cũ đã bị flush
 * @retval USART_INVALID_ARGUMENT Con trỏ NULL.
 * @retval USART_NOT_READY Chưa khởi tạo thành công.
 * @note Chỉ một nơi nhận dữ liệu; không gọi đồng thời từ task và ISR.
 * @note Khi chỉ có ORE, byte cũ trong DR có thể hợp lệ nhưng API vẫn bỏ byte.
 * @note Khi RX_ERROR, parser phải bỏ khung đang ghép và đồng bộ lại.
 */
usart_status_t usart1_try_receive_byte(uint8_t *out_byte);


/**
 * @brief Snapshot nhất quán của thống kê trong vùng tới hạn ngắn
 * @param out_stats Nơi chứa bản sao
 * @return USART_OK, USART_INVALID_ARGUMENT, USART_NOT_READY
 */
usart_status_t usart1_get_stats(usart_stats_t *out_stats);

/**
 * @brief Snapshot: queue TX rỗng và TC = 1 mới là đã truyền xong trên dây
 * @param out_idle nơi chứa kết quả
 * @return USART_OK, USART_INVALID_ARGUMENT, USART_NOT_READY
 */
usart_status_t usart1_tx_is_idle(bool *out_idle);

#endif /* USART_H_ */
