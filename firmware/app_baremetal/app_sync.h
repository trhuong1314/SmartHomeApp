/** @file app_sync.h
 * @brief Bảo vệ bản chụp ngắn giữa task. Không chờ I2C trong vùng này.
 */
#ifndef APP_SYNC_H
#define APP_SYNC_H
#ifdef APP_FREERTOS
#include "FreeRTOS.h"
#include "task.h"
#define SNAPSHOT_ENTER() taskENTER_CRITICAL()
#define SNAPSHOT_EXIT() taskEXIT_CRITICAL()
#else
#define SNAPSHOT_ENTER() ((void)0)
#define SNAPSHOT_EXIT() ((void)0)
#endif
#endif
