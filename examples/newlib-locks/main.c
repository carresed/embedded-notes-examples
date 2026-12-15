/*
 * FreeRTOS + newlib: malloc from several tasks needs __malloc_lock (STM32U575).
 * Article: https://blog.carrese.eu/articles/2026-12-13-freertos-newlib-malloc-printf-heap-corruption/
 *
 * Two equal-priority tasks (time-sliced) allocate, fill with their own pattern, yield, verify and
 * free: the article's stress test. configUSE_NEWLIB_REENTRANT = 1 gives every task its own
 * struct _reent (FreeRTOSConfig.h); __malloc_lock/__malloc_unlock make newlib's one global heap
 * safe. Three builds from this file (see CMakeLists.txt):
 *   newlib-locks           locks with vTaskSuspendAll()/xTaskResumeAll()        (default)
 *   newlib-locks-critical  locks with taskENTER_CRITICAL()/taskEXIT_CRITICAL()  (MALLOC_LOCK_MODE=2)
 *   newlib-locks-nolock    no hooks: newlib's no-op lock from libc.a            (MALLOC_LOCK_MODE=0)
 * The nolock build is the bug: expect g_heap_errors to move or a HardFault in _malloc_r/_free_r.
 * It is not guaranteed to fail within a given time ("absence of failure does not prove safety").
 *
 * Board: NUCLEO-U575ZI-Q, 4 MHz MSIS (reset default). LD1 (green, PC7), driven by a monitor task:
 *   0.5 s blink      = running, g_heap_errors == 0
 *   steady on        = g_heap_errors != 0 (the article's overlap symptom)
 * With a debugger: g_heap_errors, g_stack_free_words, g_malloc_lock_calls (must be > 0
 * in the lock builds, 0 in nolock: this is the article's "is my hook the one linked?" check).
 * Also check the map file: build/<type>/bin/newlib-locks.map has one __malloc_lock, from main.c.
 */
#include <stdint.h>
#include "stm32u5xx.h"

/* ---- Code from the article ---- */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
volatile uint32_t g_heap_errors;
static void stress_task(void *arg)
{
    const uint8_t pattern = (uint8_t)(uintptr_t)arg;
    for (;;) {
        size_t n = 16u + (size_t)(rand() % 200);   /* note: rand() itself uses _reent state */
        uint8_t *p = malloc(n);
        if (p == NULL) { continue; }
        memset(p, pattern, n);
        taskYIELD();                               /* widen the race window */
        for (size_t i = 0; i < n; i++) {
            if (p[i] != pattern) { g_heap_errors++; break; }
        }
        free(p);
    }
}
/* xTaskCreate(stress_task, "s1", 512, (void *)0xA5, 2, NULL);
   xTaskCreate(stress_task, "s2", 512, (void *)0x5A, 2, NULL); */

/* Step 2, the lock hooks. MALLOC_LOCK_MODE: 1 = scheduler lock, 2 = critical section, 0 = none. */
#ifndef MALLOC_LOCK_MODE
#define MALLOC_LOCK_MODE 1
#endif
#if MALLOC_LOCK_MODE
#include <reent.h>
volatile uint32_t g_malloc_lock_calls;             /* GLUE: the article's "count lock calls" check */
#if MALLOC_LOCK_MODE == 2
void __malloc_lock(struct _reent *r)   { (void)r; g_malloc_lock_calls++; taskENTER_CRITICAL(); }
void __malloc_unlock(struct _reent *r) { (void)r; taskEXIT_CRITICAL(); }
#else
void __malloc_lock(struct _reent *r)   { (void)r; g_malloc_lock_calls++; vTaskSuspendAll(); }
void __malloc_unlock(struct _reent *r) { (void)r; (void)xTaskResumeAll(); }
#endif
#else
volatile uint32_t g_malloc_lock_calls;             /* stays 0: libc's own __malloc_lock is a no-op */
#endif
/* ---- End of the article's code ---- */

/* ---- Glue: everything below is not in the article ---- */
#define LED_GREEN_PIN (1u << 7)                    /* BOARD: LD1, PC7 */

volatile uint32_t g_stack_free_words;              /* high-water mark of a stress task */
static TaskHandle_t s_task[2];

void vAssertCalled(void)
{
    taskDISABLE_INTERRUPTS();
    for (volatile uint32_t i = 0; i < 400000; i++) { }
    NVIC_SystemReset();                            /* a reset is always possible: no spinning forever */
}

static void monitor_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        g_stack_free_words = uxTaskGetStackHighWaterMark(s_task[0]);
        if (g_heap_errors) {
            GPIOC->BSRR = LED_GREEN_PIN;           /* steady on */
        } else {
            GPIOC->ODR ^= LED_GREEN_PIN;
        }
    }
}

int main(void)
{
    RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIOCEN;
    (void)RCC->AHB2ENR1;
    GPIOC->MODER = (GPIOC->MODER & ~(3u << (2 * 7))) | (1u << (2 * 7));      /* PC7 output */

    /* Start-up pause with the scheduler not running: the debugger can always connect. */
    for (volatile uint32_t i = 0; i < 400000; i++) { }

    xTaskCreate(stress_task, "s1", 512, (void *)0xA5, 2, &s_task[0]);
    xTaskCreate(stress_task, "s2", 512, (void *)0x5A, 2, &s_task[1]);
    xTaskCreate(monitor_task, "mon", 256, NULL, 3, NULL);
    vTaskStartScheduler();
    vAssertCalled();                               /* only reached if the heap is too small */
    return 0;
}
