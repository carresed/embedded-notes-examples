/* FreeRTOS configuration for the STM32U575 (Cortex-M33, TrustZone disabled, port ARM_CM33_NTZ). */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include <stdint.h>
extern uint32_t SystemCoreClock;
void vAssertCalled(void);

#define configUSE_PREEMPTION                    1
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configCPU_CLOCK_HZ                      SystemCoreClock
#define configTICK_RATE_HZ                      1000
#define configMAX_PRIORITIES                    5
#define configMINIMAL_STACK_SIZE                128
#define configTOTAL_HEAP_SIZE                   (24 * 1024)
#define configMAX_TASK_NAME_LEN                 12
#define configUSE_16_BIT_TICKS                  0
#define configUSE_MUTEXES                       0
#define configUSE_TIMERS                        0
#define configUSE_TASK_NOTIFICATIONS            1
#define configSUPPORT_STATIC_ALLOCATION         0
#define configSUPPORT_DYNAMIC_ALLOCATION        1

/* Article, step 1: a struct _reent in every TCB (errno, stdio, strtok/rand state per task).
   It does NOT lock the heap: that is what __malloc_lock/__malloc_unlock in main.c are for. */
#define configUSE_NEWLIB_REENTRANT              1


/* Cortex-M33 without TrustZone, FPU present, no MPU wrappers. */
#define configENABLE_FPU                        1
#define configENABLE_MPU                        0
#define configENABLE_TRUSTZONE                  0
#define configRUN_FREERTOS_SECURE_ONLY          1

/* STM32U5 implements 4 priority bits. Interrupts that call FreeRTOS "FromISR" functions must use a
   numeric priority >= 5. */
#define configPRIO_BITS                         4
#define configKERNEL_INTERRUPT_PRIORITY         (15 << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    (5 << (8 - configPRIO_BITS))

#define configASSERT(x)                         do { if ((x) == 0) { vAssertCalled(); } } while (0)

#define INCLUDE_vTaskDelay                      1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_uxTaskGetStackHighWaterMark     1

/* The startup file's vector table uses the CMSIS handler names. */
#define vPortSVCHandler                         SVC_Handler
#define xPortPendSVHandler                      PendSV_Handler
#define xPortSysTickHandler                     SysTick_Handler

#endif
