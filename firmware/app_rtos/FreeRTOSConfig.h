/** @file FreeRTOSConfig.h
 * @brief STM32F103C8T6, HSI 8 MHz, GCC ARM_CM3. Cấp phát hoàn toàn tĩnh.
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H
#include <stdint.h>
extern uint32_t SystemCoreClock;
void rtos_fault(const char *file, unsigned line);

#define configCPU_CLOCK_HZ SystemCoreClock
#ifdef SMART_HOME_TRACE
void runtime_trace_switch(const char *name);
#define traceTASK_SWITCHED_IN() runtime_trace_switch(pxCurrentTCB->pcTaskName)
#endif
#define configTICK_RATE_HZ 1000U
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
#define configUSE_PREEMPTION 1
#define configUSE_TIME_SLICING 1
#define configUSE_IDLE_HOOK 1
#define configUSE_TICK_HOOK 0
#define configMAX_PRIORITIES 6
#define configMAX_TASK_NAME_LEN 12
#define configMINIMAL_STACK_SIZE 128U
#define configSUPPORT_DYNAMIC_ALLOCATION 0
#define configSUPPORT_STATIC_ALLOCATION 1
#define configKERNEL_PROVIDED_STATIC_MEMORY 1
#define configUSE_MUTEXES 1
#define configUSE_TIMERS 0
/* Kernel 11.1.0 vẫn biên dịch callback cấp nhớ cả khi timer task bị tắt. */
#define configTIMER_TASK_STACK_DEPTH configMINIMAL_STACK_SIZE
#define configCHECK_FOR_STACK_OVERFLOW 2
#define configCHECK_HANDLER_INSTALLATION 1
#define configASSERT(x) do { if (!(x)) rtos_fault(__FILE__, __LINE__); } while (0)
#define INCLUDE_xTaskDelayUntil 1
#define INCLUDE_vTaskDelay 1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
/* NVIC có 4 bit ưu tiên. TIM3, USART1, TIM2 ở mức 5, 6, 7 không gọi kernel. */
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (8U << 4U)
#define configKERNEL_INTERRUPT_PRIORITY (15U << 4U)
#define vPortSVCHandler SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler
#endif
