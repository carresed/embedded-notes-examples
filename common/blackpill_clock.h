/* 84 MHz system clock for the WeAct Black Pill STM32F401 (25 MHz HSE crystal).
 *
 *   PLL input  = 25 MHz / M(25)       = 1 MHz
 *   VCO        = 1 MHz  x N(336)      = 336 MHz
 *   SYSCLK     = 336 MHz / P(4)       = 84 MHz    (F401 maximum)
 *   PLL48CLK   = 336 MHz / Q(7)       = 48 MHz    (USB)
 *   AHB = 84 MHz, APB1 = 42 MHz (max 42), APB2 = 84 MHz
 *
 * PLLP is a 2-bit code, not the divider: 00 = /2, 01 = /4, 10 = /6, 11 = /8 (RM0368, RCC_PLLCFGR).
 * Flash: 2 wait states at 84 MHz with VDD 2.7-3.6 V (RM0368, table "Number of wait states
 * according to CPU clock frequency").
 */
#ifndef BLACKPILL_CLOCK_H
#define BLACKPILL_CLOCK_H
#include "stm32f4xx.h"

#define BLACKPILL_HCLK_HZ  84000000u
#define BLACKPILL_PCLK1_HZ 42000000u
#define BLACKPILL_PCLK2_HZ 84000000u

static inline void blackpill_clock_84mhz(void)
{
    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY)) { }

    FLASH->ACR = FLASH_ACR_LATENCY_2WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;

    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2))
              | RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_PPRE2_DIV1;

    RCC->PLLCFGR = (25u  << RCC_PLLCFGR_PLLM_Pos)
                 | (336u << RCC_PLLCFGR_PLLN_Pos)
                 | (1u   << RCC_PLLCFGR_PLLP_Pos)       /* code 01 = divide by 4 */
                 | (7u   << RCC_PLLCFGR_PLLQ_Pos)
                 | RCC_PLLCFGR_PLLSRC_HSE;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) { }

    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) { }

    SystemCoreClockUpdate();
}
#endif
