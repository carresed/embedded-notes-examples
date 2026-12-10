/* STM32F4-Discovery (STM32F407VG): 168 MHz system clock from the 8 MHz HSE (X2 crystal / ST-LINK MCO
 * is not used) and the four user LEDs PD12 (green), PD13 (orange), PD14 (red), PD15 (blue), active high.
 *
 *   PLL input  = 8 MHz / M(8)        = 1 MHz
 *   VCO        = 1 MHz x N(336)      = 336 MHz
 *   SYSCLK     = 336 MHz / P(2)      = 168 MHz    (F407 maximum)
 *   PLL48CLK   = 336 MHz / Q(7)      = 48 MHz
 *   AHB = 168 MHz, APB1 = 42 MHz (/4, max 42), APB2 = 84 MHz (/2, max 84)
 *   Timers on APB1/APB2 run at 2 x PCLK = 84 MHz / 168 MHz (RM0090, RCC dedicated clocks, TIMPRE = 0).
 * PLLP is a 2-bit code: 00 = /2. Flash: 5 wait states at 168 MHz, 2.7-3.6 V (RM0090, table 11).
 * Build with HSE_VALUE=8000000U so that SystemCoreClockUpdate() reports the right frequency.
 */
#ifndef F4DISCOVERY_H
#define F4DISCOVERY_H
#include "stm32f4xx.h"

#define F4DISCO_HCLK_HZ  168000000u
#define F4DISCO_PCLK1_HZ  42000000u
#define F4DISCO_PCLK2_HZ  84000000u

static inline void f4disco_clock_168mhz(void)
{
    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY)) { }

    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR |= PWR_CR_VOS;                       /* regulator scale 1 (reset value, set explicitly) */
    FLASH->ACR = FLASH_ACR_LATENCY_5WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;

    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2))
              | RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2;

    RCC->PLLCFGR = (8u   << RCC_PLLCFGR_PLLM_Pos)
                 | (336u << RCC_PLLCFGR_PLLN_Pos)
                 | (0u   << RCC_PLLCFGR_PLLP_Pos)       /* code 00 = divide by 2 */
                 | (7u   << RCC_PLLCFGR_PLLQ_Pos)
                 | RCC_PLLCFGR_PLLSRC_HSE;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) { }

    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) { }

    SystemCoreClockUpdate();
}

#define F4DISCO_LED_GREEN  (1u << 12)
#define F4DISCO_LED_ORANGE (1u << 13)
#define F4DISCO_LED_RED    (1u << 14)
#define F4DISCO_LED_BLUE   (1u << 15)

static inline void f4disco_leds_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIODEN;
    (void)RCC->AHB1ENR;
    GPIOD->MODER = (GPIOD->MODER & ~(GPIO_MODER_MODER12 | GPIO_MODER_MODER13 | GPIO_MODER_MODER14 | GPIO_MODER_MODER15))
                 | GPIO_MODER_MODER12_0 | GPIO_MODER_MODER13_0 | GPIO_MODER_MODER14_0 | GPIO_MODER_MODER15_0;
    GPIOD->BSRR = 0xF000u << 16;                 /* all off */
}
static inline void f4disco_led_on(uint32_t led)  { GPIOD->BSRR = led; }
static inline void f4disco_led_off(uint32_t led) { GPIOD->BSRR = led << 16; }
#endif
