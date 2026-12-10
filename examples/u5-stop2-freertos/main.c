/*
 * STM32U5 Stop 2 entered from FreeRTOS tickless idle, with the wake-up time measured.
 * Article: https://blog.carrese.eu/articles/2026-05-28-stm32u5-stop2-freertos-wakeup-budget/
 *
 * The article's vPortSuppressTicksAndSleep() policy (lock, minimum idle time, race check, trace
 * GPIO, Stop 2 entry, clock restore) is used as it is. The rest is what the article leaves to the
 * reader: the wake timer, the tick accounting and the measurement.
 *   - wake source 1: LPTIM1 on LSI, programmed for the idle time the kernel expects (it runs in Stop 2)
 *   - wake source 2: the user button (EXTI line 13, rising edge), the "tamper" input of the article
 *   - sensor_task runs every 500 ms; it holds the low-power lock for 40 ms ("sensor conversion"),
 *     so the idle time before that conversion falls back to WFI instead of Stop 2
 *   - after each timer wake the LPTIM counter gives the wake-up latency (first instruction after
 *     WFI) and the scheduling latency (first line of the task), in LSI ticks of about 31 us
 *
 * Board: NUCLEO-U575ZI-Q. Clock: MSIS 4 MHz (reset default; Stop 2 wakes on MSIS, RCC_CFGR1.STOPWUCK = 0).
 * LD1 (green, PC7) = sensor task conversion, LD2 (blue, PB7) = trace: on while in Stop 2.
 * Results (debugger): `stats`. For current/latency measurements build with -DSTOP2_DEBUG=0 (the
 * default keeps the debug connection alive in Stop, which also keeps clocks running) and look at
 * PB7 with a logic analyser / current probe.
 */
#include <stdint.h>
#include "stm32u5xx.h"

#ifndef STOP2_DEBUG
#define STOP2_DEBUG 1
#endif

#define LSI_HZ 32000u                     /* nominal; the real LSI is +-5 % or worse */

/* ---- Code from the article ---- */
#include "stm32u5xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdbool.h>

static volatile bool lp_forbidden;

void board_low_power_lock(void)   { lp_forbidden = true; }
void board_low_power_unlock(void) { lp_forbidden = false; }

static bool product_can_enter_stop2(TickType_t expected_idle_ticks)
{
    const TickType_t min_stop2_ticks = pdMS_TO_TICKS(25);

    if (lp_forbidden) {
        return false;
    }
    if (expected_idle_ticks < min_stop2_ticks) {
        return false;
    }

    /* Add product guards here: pending DMA, sensor conversion,
       flash write, radio transaction, debug mode, active UART TX, etc. */
    return true;
}

void vPortSuppressTicksAndSleep(TickType_t expected_idle_ticks)
{
    if (!product_can_enter_stop2(expected_idle_ticks)) {
        __WFI();
        return;
    }

    taskENTER_CRITICAL();

    /* Race check: an interrupt may have made a task ready while entering. */
    if (eTaskConfirmSleepModeStatus() == eAbortSleep) {
        taskEXIT_CRITICAL();
        return;
    }

    HAL_SuspendTick();
    HAL_GPIO_WritePin(LP_TRACE_GPIO_Port, LP_TRACE_Pin, GPIO_PIN_SET);

    /* FIX: the wake timer needs to know how long the kernel can sleep (parameter added) */
    board_prepare_for_stop2(expected_idle_ticks);
    HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);

    SystemClock_Config();
    board_restore_after_stop2();

    HAL_GPIO_WritePin(LP_TRACE_GPIO_Port, LP_TRACE_Pin, GPIO_PIN_RESET);
    HAL_ResumeTick();

    taskEXIT_CRITICAL();
}
/* ---- End of the article's code ---- */

/* ---- Glue: everything below is not in the article ---- */
#define LED_GREEN_PIN (1u << 7)             /* BOARD: LD1, PC7 */

typedef struct {
    uint32_t stop2_entries;
    uint32_t timer_wakes, button_wakes;
    uint32_t wake_latency_ticks;            /* compare match -> first instruction after WFI */
    uint32_t wake_latency_max_ticks;
    uint32_t sched_latency_ticks;           /* compare match -> first line of sensor_task */
    uint32_t tamper_count;
} stats_t;
volatile stats_t stats;

static uint32_t g_t0, g_cmp, g_wake_cnt, g_expected_ticks;
static volatile uint32_t g_last_wake_was_timer;

void vAssertCalled(void)
{
    taskDISABLE_INTERRUPTS();
    for (volatile uint32_t i = 0; i < 400000; i++) { GPIOC->ODR ^= (i & 0x7FFF) == 0 ? LED_GREEN_PIN : 0; }
    NVIC_SystemReset();                     /* a reset is always possible: no spinning forever */
}

static uint32_t lptim_cnt(void)             /* asynchronous counter: read until two reads agree */
{
    uint32_t a, b;
    do { a = LPTIM1->CNT; b = LPTIM1->CNT; } while (a != b);
    return a & 0xFFFFu;
}

static void lptim_init(void)
{
    RCC->AHB3ENR |= RCC_AHB3ENR_PWREN;
    RCC->BDCR |= RCC_BDCR_LSION;                         /* LSI ~32 kHz */
    while (!(RCC->BDCR & RCC_BDCR_LSIRDY)) { }
    RCC->APB3ENR |= RCC_APB3ENR_LPTIM1EN;
    RCC->APB3SMENR |= RCC_APB3SMENR_LPTIM1SMEN;          /* clock also in Sleep and Stop */
    (void)RCC->APB3ENR;
    RCC->CCIPR3 = (RCC->CCIPR3 & ~RCC_CCIPR3_LPTIM1SEL) | RCC_CCIPR3_LPTIM1SEL_0;   /* 01 = LSI */
    LPTIM1->CCMR1 = LPTIM_CCMR1_CC1E;                    /* channel 1 in output-compare mode (CC1SEL = 0); needs the timer disabled */
    LPTIM1->CR = LPTIM_CR_ENABLE;
    LPTIM1->DIER = LPTIM_DIER_CC1IE;                     /* compare-match interrupt = Stop 2 wake-up */
    for (uint32_t i = 0; i < 100000u && !(LPTIM1->ISR & LPTIM_ISR_DIEROK); i++) { }
    LPTIM1->ICR = LPTIM_ICR_DIEROKCF;
    LPTIM1->ARR = 0xFFFF;
    while (!(LPTIM1->ISR & LPTIM_ISR_ARROK)) { }
    LPTIM1->ICR = LPTIM_ICR_ARROKCF;
    LPTIM1->CR = LPTIM_CR_ENABLE | LPTIM_CR_CNTSTRT;     /* free-running 16-bit counter, 2.05 s */
    NVIC_SetPriority(LPTIM1_IRQn, 6);                    /* >= configMAX_SYSCALL priority */
}

void LPTIM1_IRQHandler(void) { LPTIM1->ICR = LPTIM_ICR_CC1CF; }

void board_prepare_for_stop2(uint32_t expected_idle_ticks)
{
    uint32_t ms = expected_idle_ticks * 1000u / configTICK_RATE_HZ;
    if (ms > 1900u) ms = 1900u;                          /* the counter wraps after 2.05 s */
    g_expected_ticks = ms * configTICK_RATE_HZ / 1000u;
    g_t0 = lptim_cnt();
    g_cmp = (g_t0 + ms * (LSI_HZ / 1000u)) & 0xFFFFu;
    LPTIM1->CCR1 = g_cmp;
    for (uint32_t i = 0; i < 100000u && !(LPTIM1->ISR & LPTIM_ISR_CMP1OK); i++) { }
    LPTIM1->ICR = LPTIM_ICR_CMP1OKCF | LPTIM_ICR_CC1CF;
    NVIC_ClearPendingIRQ(LPTIM1_IRQn);
    NVIC_EnableIRQ(LPTIM1_IRQn);                         /* wake source 1 (EXTI13 is always enabled) */
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
    stats.stop2_entries++;
}

/* Stop 2 entry. RM0456, "Stop 2 mode": LPMS = 010, SLEEPDEEP, WFI. Wake clock: MSIS (STOPWUCK = 0). */
void HAL_PWREx_EnterSTOP2Mode(uint32_t entry)
{
    (void)entry;
    PWR->CR1 = (PWR->CR1 & ~PWR_CR1_LPMS) | PWR_CR1_LPMS_1;
    SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
    __DSB();
    __WFI();
    g_wake_cnt = lptim_cnt();                            /* first thing after the wake-up */
    SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
    PWR->CR1 &= ~PWR_CR1_LPMS;
}

/* SYSCLK after Stop 2 is MSIS at the range it had; with a PLL this is where it would be restored. */
void SystemClock_Config(void)
{
    RCC->CFGR1 &= ~RCC_CFGR1_STOPWUCK;                   /* wake on MSIS (lowest wake-up time) */
}

/* Called with the scheduler suspended: give the time spent in Stop 2 back to the kernel. */
void board_restore_after_stop2(void)
{
    uint32_t timer = (LPTIM1->ISR & LPTIM_ISR_CC1IF) != 0;
    uint32_t elapsed_ms = ((g_wake_cnt - g_t0) & 0xFFFFu) / (LSI_HZ / 1000u);
    uint32_t steps = timer ? g_expected_ticks - 1u : elapsed_ms * configTICK_RATE_HZ / 1000u;
    if (steps > g_expected_ticks - 1u) steps = g_expected_ticks - 1u;

    LPTIM1->ICR = LPTIM_ICR_CC1CF;
    NVIC_DisableIRQ(LPTIM1_IRQn);
    NVIC_ClearPendingIRQ(LPTIM1_IRQn);

    vTaskStepTick(steps);
    SysTick->VAL = 0;
    if (timer) {
        SCB->ICSR = SCB_ICSR_PENDSTSET_Msk;              /* the last tick of the idle period */
        uint32_t lat = (g_wake_cnt - g_cmp) & 0xFFFFu;
        stats.wake_latency_ticks = lat;
        if (lat > stats.wake_latency_max_ticks) stats.wake_latency_max_ticks = lat;
        stats.timer_wakes++;
    } else {
        stats.button_wakes++;
    }
    g_last_wake_was_timer = timer;
}

static TaskHandle_t tamper_handle;

void EXTI13_IRQHandler(void)
{
    BaseType_t woken = pdFALSE;
    EXTI->RPR1 = EXTI_RPR1_RPIF13;                       /* clear the pending flag (write 1) */
    vTaskNotifyGiveFromISR(tamper_handle, &woken);
    portYIELD_FROM_ISR(woken);
}

static void tamper_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        stats.tamper_count++;                            /* the article would timestamp the edge here */
    }
}

static void sensor_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(500));
        if (g_last_wake_was_timer) {
            g_last_wake_was_timer = 0;
            stats.sched_latency_ticks = (lptim_cnt() - g_cmp) & 0xFFFFu;
        }
        board_low_power_lock();                          /* "sensor conversion": no Stop 2 now */
        GPIOC->BSRR = LED_GREEN_PIN;
        vTaskDelay(pdMS_TO_TICKS(40));
        GPIOC->BSRR = LED_GREEN_PIN << 16;
        board_low_power_unlock();
    }
}

static void board_init(void)
{
    RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIOBEN | RCC_AHB2ENR1_GPIOCEN;
    (void)RCC->AHB2ENR1;
    GPIOC->MODER = (GPIOC->MODER & ~(3u << (2 * 7))) | (1u << (2 * 7));      /* PC7 output */
    GPIOB->MODER = (GPIOB->MODER & ~(3u << (2 * 7))) | (1u << (2 * 7));      /* PB7 output (trace) */
    GPIOC->MODER &= ~(3u << (2 * 13));                                        /* PC13 input: user button */

    /* EXTI13 <- port C (EXTICR4 byte 1), rising edge, interrupt unmasked */
    EXTI->EXTICR[3] = (EXTI->EXTICR[3] & ~(0xFFu << 8)) | (2u << 8);
    EXTI->RTSR1 |= EXTI_RTSR1_RT13;
    EXTI->IMR1  |= EXTI_IMR1_IM13;
    NVIC_SetPriority(EXTI13_IRQn, 6);
    NVIC_EnableIRQ(EXTI13_IRQn);

    RCC->CFGR1 &= ~RCC_CFGR1_STOPWUCK;                   /* Stop wake-up clock: MSIS */
#if STOP2_DEBUG
    DBGMCU->CR |= DBGMCU_CR_DBG_STOP;                    /* keep the debugger attached in Stop (raises current) */
#endif
}

int main(void)
{
    board_init();
    lptim_init();
    xTaskCreate(sensor_task, "sensor", 256, NULL, 2, NULL);
    xTaskCreate(tamper_task, "tamper", 256, NULL, 3, &tamper_handle);
    vTaskStartScheduler();
    vAssertCalled();                                      /* only reached if the heap is too small */
    return 0;
}
