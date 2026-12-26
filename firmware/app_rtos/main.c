/** @file main.c
 * @brief FreeRTOS dùng lại các hàm poll của bản bare-metal, không dùng super-loop.
 */
#include "stm32f103xb.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "queue.h"
#include "app.h"
#include "clock_ms.h"
#include "timebase_us.h"
#include "led.h"
#include "stepper_tim.h"
#include "display.h"

#define HSI_HZ 8000000U
#define DISPLAY_PERIOD_MS 200U
#define CONTROL_WAIT_TICKS 2U
#define TASK_WORDS 256U
#define TASK_COUNT 6U

static StaticSemaphore_t control_storage;
static SemaphoreHandle_t control_lock;
static StaticQueue_t lcd_storage;
static uint8_t lcd_buffer[sizeof(bt_status_t)];
static QueueHandle_t lcd_queue;

static volatile unsigned fault_line;
static const char *volatile fault_source;
static volatile uint32_t lock_misses;
static volatile oled_status_t obs_oled;
static volatile UBaseType_t free_words[TASK_COUNT];
static volatile uint32_t overruns[TASK_COUNT];
static StaticTask_t tcbs[TASK_COUNT];
static StackType_t stacks[TASK_COUNT][TASK_WORDS];
static TaskHandle_t handles[TASK_COUNT];

uint32_t timebase_now_ms(void)
{
    return (uint32_t)xTaskGetTickCount();
}

void rtos_fault(const char *file, unsigned line)
{
    __disable_irq();
    fault_source = file;
    fault_line = line;
    stepper_stop();
    led_on();
    for (;;) __WFI();
}

void vApplicationStackOverflowHook(TaskHandle_t handle, char *name)
{
    (void)handle;
    rtos_fault(name, 0U);
}

#ifdef SMART_HOME_TRACE
void runtime_trace_init(void);
void runtime_trace_poll(unsigned id, uint32_t kind);
/* Giữ clock lõi khi Idle để CYCCNT theo sát thời gian thực. */
void vApplicationIdleHook(void) {}
#else
void vApplicationIdleHook(void) { __WFI(); }
#endif

static void control(void)
{
    static uint32_t last_update;
    static bool published, previous_alarm;
    if (xSemaphoreTake(control_lock, CONTROL_WAIT_TICKS) != pdTRUE) {
        ++lock_misses;
        return;
    }
    app_curtain_poll();
    app_door_poll();
    app_led_poll();
    const uint32_t now = timebase_now_ms();
    if (!published || now - last_update >= DISPLAY_PERIOD_MS ||
        previous_alarm != app_gas_alarm_active()) {
        bt_status_t data = {.lock = app_door_status()};
        app_environment_status(&data, now);
        app_gas_status(&data, now);
        app_curtain_status(&data);
        /* Giữ duy nhất bản mới nhất. Các chuỗi trạng thái có thời gian sống tĩnh. */
        const BaseType_t queued = xQueueOverwrite(lcd_queue, &data);
        configASSERT(queued == pdPASS);
        previous_alarm = data.alarm;
        last_update = now;
        published = true;
    }
    const BaseType_t released = xSemaphoreGive(control_lock);
    configASSERT(released == pdTRUE);
}

static void bluetooth(void)
{
    /* Lệnh từ điện thoại dùng cùng module điều khiển khóa cửa và rèm.
     * Không giữ mutex trong lúc đợi truyền byte ra dây. */
    if (xSemaphoreTake(control_lock, CONTROL_WAIT_TICKS) == pdTRUE) {
        app_uart_poll();
        const BaseType_t released = xSemaphoreGive(control_lock);
        configASSERT(released == pdTRUE);
    } else ++lock_misses;
}

/* Light sở hữu I2C1. Phần quét RC522 tạm ngưng ở bản demo. */
static void light(void)
{
    app_light_poll(true);
#if 0 /* Khôi phục phần này khi dùng lại RC522. */
    app_door_reader_poll();
    if (!app_door_card_pending()) return;

    if (xSemaphoreTake(control_lock, CONTROL_WAIT_TICKS) == pdTRUE) {
        app_door_apply_card();
        const BaseType_t released = xSemaphoreGive(control_lock);
        configASSERT(released == pdTRUE);
    } else ++lock_misses;
#endif
}

static void display(void)
{
    static oled_screen_t screen;
    bt_status_t data;
    if (xQueueReceive(lcd_queue, &data, 0U) == pdPASS) {
        display_render(&screen, &data);
    }
    oled_ssd1306_poll(timebase_now_ms(), &screen);
    obs_oled = oled_ssd1306_status();
}

typedef struct {
    const char *name;
    void (*poll)(void);
    TickType_t period;
    UBaseType_t priority;
} job_t;

/* Đơn vị lịch là tick 1 ms. Chu kỳ gọi poll khác chu kỳ lấy mẫu cảm biến. */
static const job_t jobs[TASK_COUNT] = {
    {"Gas",       app_gas_poll, 1U, 5U},
    {"Control",   control,      1U, 4U},
    {"Bluetooth", bluetooth,    5U, 3U},
    {"DHT11",     app_dht_poll, 2U, 3U},
    {"Light",     light,       10U, 2U},
    {"OLED",      display,      2U, 1U}
};

static void periodic(void *arg)
{
    const job_t *job = arg;
    const unsigned id = (unsigned)(job - jobs);
    TickType_t mark = xTaskGetTickCount();
    TickType_t audit = mark;
    for (;;) {
#ifdef SMART_HOME_TRACE
        runtime_trace_poll(id, 1U);
#endif
        job->poll();
#ifdef SMART_HOME_TRACE
        runtime_trace_poll(id, 2U);
#endif
        if (mark - audit >= configTICK_RATE_HZ) {
            free_words[id] = uxTaskGetStackHighWaterMark(NULL);
            audit = mark;
        }
        if (xTaskDelayUntil(&mark, job->period) == pdFALSE) {
            /* Trễ lịch thì nhường CPU, không chạy bù liên tiếp. */
            ++overruns[id];
            vTaskDelay(1U);
            mark = xTaskGetTickCount();
        }
    }
}

int main(void)
{
    stepper_gpio_init();
    led_init();
    configASSERT(SystemCoreClock == HSI_HZ);
    configASSERT(!(RCC->CFGR & (RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 | RCC_CFGR_HPRE)));
    NVIC_SetPriorityGrouping(0U);
    app_local_init();
    app_curtain_init(HSI_HZ);
    app_gas_init(HSI_HZ);
#ifdef SMART_HOME_TRACE
    configASSERT(timebase_us_init(SystemCoreClock));
    runtime_trace_init();
#else
    (void)timebase_us_init(SystemCoreClock);
#endif
    app_dht_init(HSI_HZ);
    app_door_init(HSI_HZ);
    app_light_init();
    const i2c2_result_t bus = i2c2_init(HSI_HZ);
    configASSERT(bus == I2C2_OK);
    oled_ssd1306_init(0U);
    app_uart_init(HSI_HZ);

    control_lock = xSemaphoreCreateMutexStatic(&control_storage);
    lcd_queue = xQueueCreateStatic(1U, sizeof(bt_status_t), lcd_buffer, &lcd_storage);
    configASSERT(control_lock && lcd_queue);
    for (unsigned i = 0; i < TASK_COUNT; ++i) {
        handles[i] = xTaskCreateStatic(periodic, jobs[i].name, TASK_WORDS,
                                       (void *)&jobs[i], jobs[i].priority, stacks[i], &tcbs[i]);
        configASSERT(handles[i]);
    }
    vTaskStartScheduler();
    rtos_fault(__FILE__, __LINE__);
}
