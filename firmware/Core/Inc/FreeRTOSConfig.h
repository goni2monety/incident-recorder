/* ЛР4: конфігурація FreeRTOS для STM32F103 (Cortex-M3, 72 МГц). */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H
#include <stdint.h>
extern uint32_t SystemCoreClock;
extern uint32_t perf_us_rt(void);

#define configUSE_PREEMPTION                    1
#define configUSE_TIME_SLICING                  1
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     1
#define configCPU_CLOCK_HZ                      (SystemCoreClock)
#ifndef RTOS_TICK_HZ
#define RTOS_TICK_HZ 1000
#endif
#define configTICK_RATE_HZ                      ((TickType_t)RTOS_TICK_HZ)
#define configMAX_PRIORITIES                    8
#define configMINIMAL_STACK_SIZE                ((uint16_t)128)
#define configTOTAL_HEAP_SIZE                   ((size_t)(13 * 1024))
#define configMAX_TASK_NAME_LEN                 8
#define configUSE_16_BIT_TICKS                  0
#define configUSE_MUTEXES                       1
#define configUSE_TASK_NOTIFICATIONS            1
#define configQUEUE_REGISTRY_SIZE               0
#define configUSE_TIMERS                        0
#define configUSE_NEWLIB_REENTRANT              0
#define configSUPPORT_DYNAMIC_ALLOCATION        0   /* ЛР5: уся памʼять статична */
#define configSUPPORT_STATIC_ALLOCATION         1
#define configCHECK_FOR_STACK_OVERFLOW          2
#define configUSE_MALLOC_FAILED_HOOK            0
#define configUSE_TRACE_FACILITY                1
#define configGENERATE_RUN_TIME_STATS           1
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS() do {} while (0)
#define portGET_RUN_TIME_COUNTER_VALUE()        perf_us_rt()

#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_vTaskPrioritySet                1
#define INCLUDE_uxTaskPriorityGet               1
#define INCLUDE_uxTaskGetStackHighWaterMark     1
#define INCLUDE_xTaskGetIdleTaskHandle          1
#define INCLUDE_xTaskGetCurrentTaskHandle       1

#define configPRIO_BITS                         4
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY 15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY         (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
/* port.c: Wokwi не повертає записані біти NVIC_IPR (читає 0) — перевірки порту вимкнено лише для нього */
#ifdef RTOS_PORT_NO_ASSERT
#define configASSERT(x) ((void)0)
#else
extern void rtos_assert(const char *f, int l);
#define configASSERT(x) do { if ((x) == 0) { rtos_assert(__FILE__, __LINE__); } } while (0)
#endif

#define vPortSVCHandler    SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler port_systick
void vPortWokwiSkipYield(void);
#define traceTASK_SWITCHED_IN() vPortWokwiSkipYield()
#endif
