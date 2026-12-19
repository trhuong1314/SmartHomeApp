/** @file usart.c
 * @brief Cấu hình USART1 và gửi/nhận byte không chặn.
 */
#include "usart.h"
#include "stm32f103xb.h"

/* Mapping USART1 mặc định, đối chiếu CN7 trong tài liệu pinout. */
#define USART1_TX_PIN 9U
#define USART1_RX_PIN 10U
#define USART1_GPIO_CONFIG_MASK (GPIO_CRH_MODE9 | GPIO_CRH_CNF9 | GPIO_CRH_MODE10 | GPIO_CRH_CNF10)
#define USART1_GPIO_CONFIG (GPIO_CRH_MODE9_1 | GPIO_CRH_CNF9_1 | GPIO_CRH_CNF10_0)
#define USART1_RX_ERROR_MASK (USART_SR_ORE | USART_SR_NE | USART_SR_PE | USART_SR_FE)
#define USART1_DATA_8BIT_MASK 0xFFU

#define USART1_RX_BUFFER_SIZE	128U
#define USART1_TX_BUFFER_SIZE	64U
#define USART1_IRQ_PRIORITY		6U

/* Kiểm tra biên dịch: kích thước >= 2 và là lũy thừa 2 (mask quay vòng). */
#if (USART1_RX_BUFFER_SIZE < 2U) || ((USART1_RX_BUFFER_SIZE & (USART1_RX_BUFFER_SIZE - 1U)) != 0U)
#error "USART1_RX_BUFFER_SIZE phai la luy thua 2 va >= 2"
#endif
#if (USART1_TX_BUFFER_SIZE < 2U) || ((USART1_TX_BUFFER_SIZE & (USART1_TX_BUFFER_SIZE - 1U)) != 0U)
#error "USART1_TX_BUFFER_SIZE phai la luy thua 2 va >= 2"
#endif

static uint8_t rx_buffer[USART1_RX_BUFFER_SIZE];
static uint8_t tx_buffer[USART1_TX_BUFFER_SIZE];
static volatile uint32_t rx_head, rx_tail;
static volatile uint32_t tx_head, tx_tail;
static volatile uint8_t rx_fault_pending;
static volatile usart_stats_t stats;
/* Ghi nhận USART1 đã được cấu hình thành công. */
static uint8_t usart1_initialized = 0;

// Tiện ích ring buffer [0;cap)
static inline uint32_t next_idx(uint32_t i, uint32_t cap)
{
		return (i + 1U) & (cap - 1U);
}

static inline int rb_is_empty(uint32_t head, uint32_t tail)
{
	return head == tail;
}

static inline int rb_is_full(uint32_t head, uint32_t tail, uint32_t cap)
{
	return next_idx(head, cap) == tail;
}

// Vùng tới hạn ngắn: lưu/khôi phục PRIMASK
static inline uint32_t critical_enter(void)
{
	uint32_t saved = __get_PRIMASK();
	__disable_irq();
	return saved;
}

static inline void critical_exit(uint32_t saved)
{
	__set_PRIMASK(saved);
}

void USART1_IRQHandler(void)
{
	// Snapshot SR, xử lý RX/lỗi trước để giảm độ trễ nhận
	uint32_t sr = USART1->SR;

	// RXNE hoặc lỗi: đọc DR đúng một lần, phân loại và tăng bộ đếm
	if ((sr & (USART_SR_RXNE | USART1_RX_ERROR_MASK)) != 0U)
	{
		uint8_t byte = (uint8_t)(USART1->DR & USART1_DATA_8BIT_MASK); // đọc DR và xóa RXNE/ORE

		if ((sr & USART1_RX_ERROR_MASK) != 0U)
		{
			if (sr & USART_SR_ORE) 	stats.rx_ore_count++;
			if (sr & USART_SR_FE) 	stats.rx_fe_count++;
			if (sr & USART_SR_PE) 	stats.rx_pe_count++;
			if (sr & USART_SR_NE) 	stats.rx_ne_count++;
			rx_fault_pending = 1U;
			/* ORE có thể tồn tại khi RXNE = 0; khi đó không có byte để đếm bỏ. */
			if ((sr & USART_SR_RXNE) != 0U) stats.rx_dropped_fault++;
		} else if (rx_fault_pending != 0)
		{
			// Có lỗi/cờ lỗi đang chờ/queue đầy: bỏ byte
			stats.rx_dropped_fault++;
		} else if (rb_is_full(rx_head, rx_tail, USART1_RX_BUFFER_SIZE))
		{
			stats.rx_dropped_full++;
			rx_fault_pending = 1U;		// đầy queue cùng là chuỗi gián đoạn
		} else {
			// Còn chỗ và byte hợp lệ: ghi buffer rồi cập nhật rx_head
			rx_buffer[rx_head] = byte;
			rx_head = next_idx(rx_head, USART1_RX_BUFFER_SIZE);
			stats.rx_bytes_enqueued++;
		}
	}

	// Nếu TXE và TXEIE: lấy tối đa một byte TX, ghi DR, cập nhật tail
	if ((USART1->CR1 & USART_CR1_TXEIE) != 0U && (sr & USART_SR_TXE) != 0U)
	{
		if (!rb_is_empty(tx_head, tx_tail))
		{
			USART1->DR = tx_buffer[tx_tail];
			tx_tail = next_idx(tx_tail, USART1_TX_BUFFER_SIZE);
			stats.tx_bytes_written++;
		}
		// Nếu TX hết queue, tắt TXEIE, giữ nguyên RXNEIE/UE/TE/RE
		if (rb_is_empty(tx_head, tx_tail)){
			USART1->CR1 &= ~USART_CR1_TXEIE;
		}
	}
}

usart_status_t usart1_init(uint32_t pclk2_hz, uint32_t baud_rate)
{
	if (pclk2_hz == 0U || baud_rate == 0U)
		return USART_INVALID_ARGUMENT;

	/* Làm tròn PCLK2/baud, dùng 64 bit để tránh tràn khi cộng. */
	uint32_t brr_val = (uint32_t)(((uint64_t)pclk2_hz + (baud_rate / 2U)) / baud_rate);

	// BRR hợp lệ trong khoảng 0x10 (16) đến 0xFFFF (65535)
	if (brr_val < 0x10U || brr_val > 0xFFFFU)
		return USART_INVALID_ARGUMENT;

	// Tắt IRQ USART trong NVIC trước khi cấu hình
	NVIC_DisableIRQ(USART1_IRQn);
	/* Tham số sai không làm thay đổi trạng thái cấu hình trước đó. */
	usart1_initialized = 0U;

	/* Cấp clock cho GPIOA và USART1 trước khi cấu hình. */
	RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_USART1EN;
	(void)RCC->APB2ENR; /* Đọc lại thanh ghi sau khi bật clock. */
	/* Tắt bộ thu/phát và nguồn ngắt trong suốt quá trình chuẩn bị. */
	USART1->CR1 = 0U;

	/* PA9: AF push-pull 2 MHz. PA10: input floating, thiết bị ngoài lái RX. */
	uint32_t crh = GPIOA->CRH;
	crh &= ~USART1_GPIO_CONFIG_MASK;
	crh |= USART1_GPIO_CONFIG;
	GPIOA->CRH = crh;

	/* Chọn 1 stop bit và tắt đầu ra clock đồng bộ. */
	USART1->CR2 = 0;

	/* Tắt điều khiển luồng phần cứng, DMA và ngắt lỗi. */
	USART1->CR3 = 0;

	/* Đặt baud trước khi bật USART, bộ phát và bộ thu. */
	USART1->BRR = brr_val;

	// Reset queue, cờ lỗi, thống kê
	rx_head = rx_tail = 0U;
	tx_head = tx_tail = 0U;
	rx_fault_pending = 0U;
	stats.rx_bytes_enqueued = 0U;
	stats.rx_dropped_fault = 0U;
	stats.rx_dropped_full = 0U;
	stats.rx_fe_count = 0U;
	stats.rx_ne_count = 0U;
	stats.rx_ore_count = 0U;
	stats.rx_pe_count = 0U;
	stats.tx_bytes_written = 0U;
	stats.tx_queue_full = 0U;

	// Loại trạng thái nhận cũ: đọc SR rồi DR
	(void)USART1->SR;
	(void)USART1->DR;

	// Đặt ưu tiên trong NVIC
	NVIC_SetPriority(USART1_IRQn, USART1_IRQ_PRIORITY);
	NVIC_ClearPendingIRQ(USART1_IRQn);

	usart1_initialized = 1;

	/* Bật UE/TE/RE, RXNEIE. TXEIE giữ tắt cho tới lần enqueue đầu. */
	USART1->CR1 |= (USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE);

	// Chỉ enable IRQ sau khi trạng thái phần mềm đã sẵn sàng.
	NVIC_EnableIRQ(USART1_IRQn);

	return USART_OK;
}

usart_status_t usart1_try_send_byte(uint8_t byte)
{
	if (usart1_initialized == 0)
		return USART_NOT_READY;

	uint32_t saved = critical_enter();
	usart_status_t ret;

	if (rb_is_full(tx_head, tx_tail, USART1_TX_BUFFER_SIZE)){
		stats.tx_queue_full++;
		ret = USART_BUSY;
	} else {
		tx_buffer[tx_head] = byte;
		tx_head = next_idx(tx_head, USART1_TX_BUFFER_SIZE);
		// Công bố head TRƯỚC khi bật TXEIE: ISR không thể thấy queue rỗng giữa enqueue và kích hoạt
		USART1->CR1 |= USART_CR1_TXEIE;
		ret = USART_OK;
	}
	critical_exit(saved);
	return ret;
}

usart_status_t usart1_try_receive_byte(uint8_t *out_byte)
{
	// Kiểm tra trạng thái con trỏ đầu vào và trạng thái khởi tạo
	if (out_byte == 0) return USART_INVALID_ARGUMENT;
	if (!usart1_initialized) return USART_NOT_READY;

	uint32_t saved = critical_enter();
	usart_status_t ret;

	if (rx_fault_pending != 0U){
		// Bỏ toàn bộ queue cũ, xóa cờ, báo lỗi. Không ghi out_byte
		rx_tail = rx_head;
		rx_fault_pending = 0U;
		ret = USART_RX_ERROR;
	} else if (rb_is_empty(rx_head, rx_tail)) {
		ret = USART_NO_DATA;
	} else {
		*out_byte = rx_buffer[rx_tail];
		rx_tail = next_idx(rx_tail, USART1_RX_BUFFER_SIZE);
		ret = USART_OK;
	}

	critical_exit(saved);
	return ret;
}

usart_status_t usart1_tx_is_idle(bool *out_idle)
{
	if (out_idle == 0) return USART_INVALID_ARGUMENT;
	if (!usart1_initialized) return USART_NOT_READY;

	// Snapshot: queue rỗng và TC=1 thì dữ liệu mới thật sự ra dây
	uint32_t saved = critical_enter();
	*out_idle = (rb_is_empty(tx_head, tx_tail) && (USART1->SR & USART_SR_TC) != 0U);
	critical_exit(saved);
	return USART_OK;
}

usart_status_t usart1_get_stats(usart_stats_t *out_stats){
	if (out_stats == 0) return USART_INVALID_ARGUMENT;
	if (!usart1_initialized) return USART_NOT_READY;

	uint32_t saved = critical_enter();
	*out_stats = stats;		// sao chép cố định trong vùng tới hạn ngắn
	critical_exit(saved);
	return USART_OK;
}
