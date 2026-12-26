/* Thu một cửa sổ hữu hạn sau khi ST-LINK ghi command = 1. */
#ifdef SMART_HOME_TRACE
#include "stm32f103xb.h"
#include "timebase_us.h"

#define TRACE_CAPACITY 256U

typedef struct {
    uint32_t cycles;
    uint32_t event;
} trace_event_t;

volatile struct {
    uint32_t command; /* 0: chờ, 1: ghi, 2: đầy và đã đóng băng */
    uint32_t magic;
    uint32_t clock_hz;
    uint32_t count;
    trace_event_t events[TRACE_CAPACITY];
} runtime_trace;

void runtime_trace_init(void)
{
    runtime_trace.magic = 0x31544853U;
    runtime_trace.clock_hz = SystemCoreClock;
}

static void record(uint32_t event)
{
    if (runtime_trace.command != 1U) return;
    /* Poll và scheduler đều là nguồn sự kiện. Công bố bản ghi trước count. */
    const uint32_t mask = __get_PRIMASK();
    __disable_irq();
    if (runtime_trace.command == 1U) {
        uint32_t i = runtime_trace.count;
        /* Cho phép kích hoạt lượt mới sau khi đã đọc lượt cũ. */
        if (i == TRACE_CAPACITY) i = 0U;
        if (i < TRACE_CAPACITY) {
            runtime_trace.events[i].cycles = timebase_cycles_now();
            runtime_trace.events[i].event = event;
            runtime_trace.count = ++i;
        }
        if (i == TRACE_CAPACITY) {
            __DMB();
            runtime_trace.command = 2U;
        }
    }
    __set_PRIMASK(mask);
}

void runtime_trace_switch(const char *name)
{
    if (runtime_trace.command != 1U) return;
    uint32_t id;
    switch (name[0]) {
    case 'G': id = 0U; break;
    case 'C': id = 1U; break;
    case 'B': id = 2U; break;
    case 'D': id = 3U; break;
    case 'L': id = name[1] == 'i' ? 4U : 5U; break;
    case 'I': id = 6U; break;
    default:  id = 7U; break;
    }
    record(id);
}

void runtime_trace_poll(unsigned id, uint32_t kind)
{
    record((kind << 8) | id);
}
#endif
