/*
 * STM32F4 RCC at register level: HSE -> PLL -> 84 MHz SYSCLK (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-12-stm32-rcc-clock-config-pll-register/
 *
 * clock_init_84mhz() follows the article step by step, with three changes marked "FIX" (see the
 * README): the PLLP field encoding, the flash wait states, and M for the Black Pill's 25 MHz
 * crystal (the article assumes an 8 MHz HSE).
 *
 * Board: Black Pill (STM32F401, 25 MHz HSE). How to check the result:
 *   - LED (PC13) toggles every 500 ms, timed by SysTick from the 84 MHz core clock. At the
 *     wrong frequency the blink rate is visibly off (at 168 MHz it would be twice as fast).
 *   - PA8 outputs MCO1 = PLL / 4 = 21 MHz for a scope or frequency counter.
 *   - With a debugger: `sws` = 2 (PLL), `SystemCoreClock` = 84000000.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

volatile uint32_t sws;

void clock_init_84mhz(void)
{
    /* 1. Enable HSE */
    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY));

    /* 2. Flash wait states for 84 MHz
       FIX: the article used FLASH_ACR_LATENCY_5WS (now corrected there). The F401 needs 2 WS at 84 MHz with
       VDD 2.7-3.6 V (RM0368); 5 WS works but makes every flash access slower. */
    FLASH->ACR = FLASH_ACR_LATENCY_2WS
               | FLASH_ACR_PRFTEN
               | FLASH_ACR_ICEN
               | FLASH_ACR_DCEN;

    /* 3. AHB/APB prescalers */
    RCC->CFGR |= RCC_CFGR_HPRE_DIV1;         /* AHB = SYSCLK / 1 */
    RCC->CFGR |= RCC_CFGR_PPRE1_DIV2;        /* APB1 = HCLK / 2 */
    RCC->CFGR |= RCC_CFGR_PPRE2_DIV1;        /* APB2 = HCLK / 1 */

    /* 4. PLL: 25 MHz / 25 * 336 / 4 = 84 MHz
       FIX: M = 25 for the Black Pill's 25 MHz crystal (article: M = 8 for an 8 MHz HSE).
       FIX: PLLP is a code, not the divider: 00 = /2, 01 = /4, 10 = /6, 11 = /8 (RM0368).
            (4 << RCC_PLLCFGR_PLLP_Pos) would set a reserved bit and leave PLLP = 00, i.e. /2
            -> 168 MHz, twice the F401 maximum. /4 is code 1. */
    RCC->PLLCFGR = (25 << RCC_PLLCFGR_PLLM_Pos)
                 | (336 << RCC_PLLCFGR_PLLN_Pos)
                 | (1  << RCC_PLLCFGR_PLLP_Pos)
                 | (7  << RCC_PLLCFGR_PLLQ_Pos)
                 | RCC_PLLCFGR_PLLSRC_HSE;

    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY));

    /* 5. Switch SYSCLK to PLL */
    RCC->CFGR |= RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS_Msk) != RCC_CFGR_SWS_PLL);

    /* 6. Optional: enable Clock Security System */
    RCC->CR |= RCC_CR_CSSON;                 /* CSS — needs NMI handler */
}

/* CSS: on an HSE failure the hardware switches SYSCLK to HSI and raises NMI. */
void NMI_Handler(void)
{
    if (RCC->CIR & RCC_CIR_CSSF) {
        RCC->CIR = RCC_CIR_CSSC;             /* clear the CSS flag */
        led_on();                            /* stays on: clock failure */
        for (;;) { }
    }
}

static volatile uint32_t ms;
void SysTick_Handler(void) { ms++; }

static void mco1_pll_div4_on_pa8(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER8) | GPIO_MODER_MODER8_1;   /* AF0 = MCO1 */
    GPIOA->OSPEEDR |= GPIO_OSPEEDER_OSPEEDR8;
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_MCO1 | RCC_CFGR_MCO1PRE))
              | RCC_CFGR_MCO1                                    /* 11 = PLL */
              | RCC_CFGR_MCO1PRE_2 | RCC_CFGR_MCO1PRE_1;         /* 110 = /4 */
}

int main(void)
{
    clock_init_84mhz();
    SystemCoreClockUpdate();
    sws = (RCC->CFGR & RCC_CFGR_SWS_Msk) >> RCC_CFGR_SWS_Pos;  /* 0b10 = PLL */

    led_init();
    mco1_pll_div4_on_pa8();
    SysTick_Config(SystemCoreClock / 1000u);

    uint32_t next = 0;
    for (;;) {
        if ((int32_t)(ms - next) >= 0) {
            next += 500u;
            GPIOC->ODR ^= GPIO_ODR_OD13;
        }
    }
}
