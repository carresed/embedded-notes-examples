/*
 * Bootloader -> application jump on Cortex-M: what to reset first (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-12-03-cortex-m-bootloader-to-app-jump-intermittent-crash/
 *
 * The "bootloader" deliberately leaves things running, like a real one would: SysTick with its
 * interrupt, TIM2 with its interrupt enabled in the NVIC and pending. jump_to_app() is the
 * routine from the article; built with NAIVE_JUMP (target bootloader-jump-naive) it only sets
 * VTOR, MSP and jumps, which is the bug the article describes.
 *
 * The article uses HAL_DeInit(). This example has no HAL, so step 1 does the same thing with
 * registers: pulse the RCC reset lines of the peripherals the bootloader used.
 *
 * Differences from the article for this board: the STM32F401xC has 256 KB of flash and 64 KB of
 * RAM, so APP_END and RAM_END are smaller; the application lives in sector 5 (0x08020000).
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

#define APP_BASE    0x08020000UL           /* start of application image   */
#define APP_END     0x08040000UL           /* end of flash (256 KB device) */
#define RAM_BASE    0x20000000UL
#define RAM_END     (RAM_BASE + 64UL * 1024UL)

static int app_is_plausible(uint32_t base)
{
    const uint32_t *vt = (const uint32_t *)base;
    uint32_t sp = vt[0];
    uint32_t pc = vt[1];

    /* erased flash reads 0xFFFFFFFF, so this also rejects "no image" */
    if (sp < RAM_BASE || sp > RAM_END) return 0;      /* SP may equal RAM end */
    if ((sp & 7U) != 0U)               return 0;      /* AAPCS: 8-byte aligned */
    if ((pc & 1U) == 0U)               return 0;      /* Thumb bit must be set */
    if (pc < APP_BASE || pc >= APP_END) return 0;
    return 1;
}

#ifndef NAIVE_JUMP
/* Register-level replacement for HAL_DeInit(): reset what this bootloader used. */
static void peripherals_deinit(void)
{
    RCC->APB1RSTR = RCC_APB1RSTR_TIM2RST;
    RCC->APB1RSTR = 0U;
    RCC->AHB1RSTR = RCC_AHB1RSTR_GPIOCRST;
    RCC->AHB1RSTR = 0U;
    RCC->APB1ENR &= ~RCC_APB1ENR_TIM2EN;
    RCC->AHB1ENR &= ~RCC_AHB1ENR_GPIOCEN;
}
#endif

__attribute__((noreturn))
void jump_to_app(uint32_t base)
{
    const uint32_t *vt = (const uint32_t *)base;
    uint32_t sp = vt[0];
    uint32_t pc = vt[1];

#ifndef NAIVE_JUMP
    /* 1. Stop what the bootloader started: DMA, UARTs, timers, clocks.
          Do this first, with interrupts still working if the drivers need them. */
    peripherals_deinit();                /* the article: HAL_DeInit() */

    __disable_irq();

    /* 2. SysTick: stop it and drop a pending exception */
    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL  = 0U;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;

    /* 3. NVIC: disable and un-pend every external interrupt */
    for (uint32_t i = 0U; i < (sizeof(NVIC->ICER) / sizeof(NVIC->ICER[0])); i++) {
        NVIC->ICER[i] = 0xFFFFFFFFU;
        NVIC->ICPR[i] = 0xFFFFFFFFU;
    }
#endif

    /* 4. Vector table of the application */
    SCB->VTOR = base;
    __DSB();
    __ISB();

#ifndef NAIVE_JUMP
    /* 5. Leave PRIMASK clear: the app expects the reset state. Every source
          is already disabled and cleared, so nothing can fire in this window. */
    __enable_irq();
#endif

    /* 6. Load MSP and branch in one asm block, so the compiler cannot emit a
          stack access between the two instructions. */
    __asm volatile ("msr msp, %0\n\t"
                    "bx   %1\n\t"
                    : : "r" (sp), "r" (pc) : );
    for (;;) { }
}

/* ---- What a typical bootloader leaves behind ---- */
static volatile uint32_t ticks;
void SysTick_Handler(void) { ticks++; }
void TIM2_IRQHandler(void) { TIM2->SR = 0U; }

int main(void)
{
    led_init();
    SysTick_Config(16000000u / 1000u);           /* 1 ms tick with interrupt */

    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;
    TIM2->PSC = 15999u;                          /* 1 kHz */
    TIM2->ARR = 99u;                             /* update every 100 ms */
    TIM2->DIER = TIM_DIER_UIE;
    TIM2->CR1 = TIM_CR1_CEN;
    NVIC_EnableIRQ(TIM2_IRQn);

    led_blink(2, 150);                           /* "bootloader running" */
    while (ticks < 500u) { }                     /* let the interrupts run a bit */

    if (app_is_plausible(APP_BASE)) {
        jump_to_app(APP_BASE);
    }
    for (;;) { led_blink(1, 1000); }             /* no application: slow blink */
}
