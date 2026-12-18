/*
 * PWM glitches when ARR/CCR are rewritten on a running timer: ARPE, OCxPE and UDIS (STM32F401).
 * Article: https://carrese.eu/blog/articles/2026-12-18-stm32-pwm-glitch-arr-ccr-preload/
 *
 * TIM3_CH1 (PA6, AF2) outputs 1 kHz PWM from a 1 MHz counter clock (16 MHz HSI, PSC = 15).
 * main() keeps switching between two valid settings: A = period 1000 us / width 800 us and
 * B = period 500 us / width 250 us, with prime-ish delays so the writes drift across the period.
 * Nothing else is needed on the board: the output is checked by the chip itself. PA6 is also read
 * back by EXTI line 6 (the pad input works while the pin is in AF mode); the ISR timestamps both
 * edges with DWT->CYCCNT and counts every period or width that is not one of the valid values
 * (tolerance 100 cycles = 6 us). No wire is required; you can also look at PA6 with a scope.
 *
 * Three builds from this file (PWM_MODE):
 *   pwm-preload-glitch-bug      0  article's init, no preload, ARR and CCR1 written directly
 *   pwm-preload-glitch-preload  1  ARPE + OC1PE set, but ARR and CCR1 still written separately
 *   pwm-preload-glitch          2  ARPE + OC1PE set, pwm_set() with UDIS (the article's fix)
 *
 * Board: Black Pill (STM32F401), 16 MHz HSI, output on PA6. LED on PC13:
 *   blinking = no bad period or width seen so far
 *   steady on = at least one bad period/width (expected for -bug within a second, for -preload
 *               after some seconds; must never happen in the default build)
 * With a debugger look at `result`: edges, bad_period, bad_width and the last bad values in CPU
 * cycles (16 per us). Valid: period 16000 or 8000, width 12800 or 4000.
 */
#include <stdint.h>
#include <assert.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

#ifndef PWM_MODE
#define PWM_MODE 2
#endif

/* ---- Code from the article ---- */

/* BOARD: F401 header instead of stm32g4xx.h; APB1ENR instead of APB1ENR1 (the article says so);
 * GPIO AF setup added in main(). */
static void pwm_init_no_preload(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;      /* plus GPIO AF setup for TIM3_CH1 */
    TIM3->PSC   = (SystemCoreClock / 1000000u) - 1u;  /* assumes APB1 prescaler = 1 */
    TIM3->ARR   = 999;
    TIM3->CCR1  = 800;
    TIM3->CCMR1 = TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1M_1;  /* PWM mode 1, OC1PE = 0 */
    TIM3->CCER  = TIM_CCER_CC1E;
    TIM3->EGR   = TIM_EGR_UG;
    TIM3->CR1   = TIM_CR1_CEN;                 /* ARPE = 0 */
}

void glitch_test(void)
{
    for (;;) {
        TIM3->CCR1 = 400;  for (volatile int i = 0; i < 1237; i++) {}
        TIM3->CCR1 = 800;  for (volatile int i = 0; i < 1013; i++) {}
        TIM3->ARR  = 499;  for (volatile int i = 0; i < 1109; i++) {}
        TIM3->ARR  = 999;  for (volatile int i = 0; i < 1291; i++) {}
    }
}

#if PWM_MODE >= 1
static void enable_preloads(void)
{
    /* 1. Enable both preloads */
    TIM3->CR1   |= TIM_CR1_ARPE;
    TIM3->CCMR1 |= TIM_CCMR1_OC1PE;
}
#endif

/* 2. Make ARR and CCR change together */
static inline void pwm_set(TIM_TypeDef *t, uint32_t arr, uint32_t ccr1)
{
    t->CR1  |= TIM_CR1_UDIS;     /* shadow registers frozen */
    t->ARR   = arr;
    t->CCR1  = ccr1;
    t->CR1  &= ~TIM_CR1_UDIS;   /* next overflow loads both */
}

/* ---- Glue: output pin, self-check, stress loop ---- */

#define CYC_PER_US 16u                     /* 16 MHz core clock */
#define TOL        100u                    /* cycles */

struct pwm_result {
    uint32_t edges;                        /* rising edges seen */
    uint32_t bad_period;
    uint32_t bad_width;
    uint32_t last_bad_period;              /* cycles */
    uint32_t last_bad_width;               /* cycles */
    uint32_t switches;                     /* A<->B changes done by main */
};
volatile struct pwm_result result;

static int near(uint32_t v, uint32_t ref)
{
    return (v + TOL >= ref) && (v <= ref + TOL);
}

/* Timestamp both edges of PA6. Valid: period 1000/500 us, width 800/250 us. */
void EXTI9_5_IRQHandler(void)
{
    static uint32_t t_rise;
    static uint32_t have_rise;
    uint32_t now = DWT->CYCCNT;
    EXTI->PR = EXTI_PR_PR6;                /* write 1 to clear */

    if (GPIOA->IDR & GPIO_IDR_ID6) {       /* rising edge: start of a period */
        if (have_rise > 4u) {              /* skip the first periods */
            uint32_t p = now - t_rise;
            if (!near(p, 1000u * CYC_PER_US) && !near(p, 500u * CYC_PER_US)) {
                result.bad_period++;
                result.last_bad_period = p;
            }
        }
        t_rise = now;
        have_rise++;
        result.edges++;
    } else if (have_rise > 4u) {           /* falling edge: end of the pulse */
        uint32_t w = now - t_rise;
        if (!near(w, 800u * CYC_PER_US) && !near(w, 250u * CYC_PER_US)) {
            result.bad_width++;
            result.last_bad_width = w;
        }
    }
}

static void monitor_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;
    SYSCFG->EXTICR[1] = (SYSCFG->EXTICR[1] & ~SYSCFG_EXTICR2_EXTI6) | SYSCFG_EXTICR2_EXTI6_PA;
    EXTI->RTSR |= EXTI_RTSR_TR6;
    EXTI->FTSR |= EXTI_FTSR_TR6;
    EXTI->PR    = EXTI_PR_PR6;
    EXTI->IMR  |= EXTI_IMR_MR6;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;
    NVIC_EnableIRQ(EXTI9_5_IRQn);
}

static void pin_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~GPIO_AFRL_AFSEL6) | (2u << GPIO_AFRL_AFSEL6_Pos);   /* TIM3_CH1 */
    GPIOA->MODER  = (GPIOA->MODER & ~GPIO_MODER_MODER6) | GPIO_MODER_MODER6_1;            /* AF */
    GPIOA->OSPEEDR |= GPIO_OSPEEDR_OSPEED6;
}

static void delay_loops(uint32_t n)
{
    for (volatile uint32_t i = 0; i < n; i++) { }
}

/* Switch to setting A or B. Writes are CCR1 then ARR, as in the article's glitch_test(). */
static void apply(int b)
{
    uint32_t arr  = b ? 499u : 999u;
    uint32_t ccr1 = b ? 250u : 800u;
#if PWM_MODE == 2
    pwm_set(TIM3, arr, ccr1);
#else
    TIM3->CCR1 = ccr1;
    TIM3->ARR  = arr;
#endif
}

int main(void)
{
    led_init();
    led_blink(2, 100);                     /* start-up pause: the debugger can always connect */
    delay_ms(500);

    SystemCoreClockUpdate();
    pin_init();
    pwm_init_no_preload();
#if PWM_MODE >= 1
    enable_preloads();
    /* Static guard from the article's "Verifying the fix". */
    assert((TIM3->CR1 & TIM_CR1_ARPE) && (TIM3->CCMR1 & TIM_CCMR1_OC1PE));
#endif
    monitor_init();

#ifdef ARTICLE_STRESS
    glitch_test();                         /* scope only: includes CCR > ARR, the monitor will flag it */
#endif

    uint32_t n = 0;
    for (;;) {
        apply(0);  delay_loops(1237);
        apply(1);  delay_loops(1013);
        apply(0);  delay_loops(1109);
        apply(1);  delay_loops(1291);
        result.switches += 4u;
        if (result.bad_period || result.bad_width) {
            led_on();
        } else if ((++n % 200u) == 0u) {
            GPIOC->ODR ^= GPIO_ODR_OD13;
        }
    }
}
