#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef uint32_t TickType_t; typedef int BaseType_t; typedef uint32_t UBaseType_t;
#define pdMS_TO_TICKS(x) ((TickType_t)(x))
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define pdFAIL 0
#define portMAX_DELAY 0xffffffffu
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
void host_task_enter_critical(portMUX_TYPE *m);
void host_task_exit_critical(portMUX_TYPE *m);
#define taskENTER_CRITICAL(m) host_task_enter_critical(m)
#define taskEXIT_CRITICAL(m)  host_task_exit_critical(m)
#define portENTER_CRITICAL(m) host_task_enter_critical(m)
#define portEXIT_CRITICAL(m)  host_task_exit_critical(m)
#ifdef __cplusplus
}
#endif
#define BIT0 (1u << 0)
#define BIT1 (1u << 1)
#define BIT2 (1u << 2)
#define BIT3 (1u << 3)
#define BIT4 (1u << 4)
#define BIT5 (1u << 5)
#define BIT6 (1u << 6)
#define BIT7 (1u << 7)
