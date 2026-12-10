/*
 * STM32F411 from HSI to 100 MHz: PLL dividers and flash latency at register level.
 * Article: https://blog.carrese.eu/articles/2026-05-31-stm32-rcc-pll-flash-latency/
 *
 * SystemClock_HSI_100MHz() is the article's practical example. The voltage scale 1 and PLLQ
 * lines were missing in the original and are now in the article too. The regulator must be in
 * voltage scale 1 before the PLL is turned on, because the F411 leaves reset in scale 2, which
 * is specified up to 84 MHz only (RM0383, PWR_CR.VOS; the new scale is applied when the PLL is
 * enabled). See the README for the other notes on this article.
 *
 *   PLL input = 16 MHz HSI / M(8) = 2 MHz, VCO = 2 MHz x N(100) = 200 MHz,
 *   SYSCLK = 200 MHz / P(2) = 100 MHz; APB1 = 50 MHz (max 50), APB2 = 100 MHz.
 *
 * Board: Black Pill STM32F411 (WeAct). LED PC13 toggles every 500 ms from SysTick at 100 MHz.
 * Debugger: SystemCoreClock = 100000000, PWR->CR VOS = 3 (scale 1).
 */
#include <stdint.h>
#include "stm32f4xx.h"

void SystemClock_HSI_100MHz(void) {
    // Voltage scale 1 for 100 MHz (missing in the original article, now added there).
    // PWR clock on, VOS = 11.
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC->APB1ENR;
    PWR->CR = (PWR->CR & ~PWR_CR_VOS) | PWR_CR_VOS;

    // 1. Flash: 3 wait-states for 100 MHz
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN
               | FLASH_ACR_LATENCY_3WS;

    // 2. PLL: HSI16 / 8 * 100 / 2 = 100 MHz
    // On STM32F411 PLLP=0b00 maps to P=2
    RCC->PLLCFGR = (8 << RCC_PLLCFGR_PLLM_Pos)
                 | (100 << RCC_PLLCFGR_PLLN_Pos)
                 | (0 << RCC_PLLCFGR_PLLP_Pos)
                 | (5 << RCC_PLLCFGR_PLLQ_Pos)   // Q = 5: 200 / 5 = 40 MHz (USB is not usable with this VCO)
                 | RCC_PLLCFGR_PLLSRC_HSI;

    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY));

    // 3. AHB/APB prescalers
    RCC->CFGR = RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_PPRE2_DIV1;

    // 4. Switch
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW_Msk) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS_Msk) != RCC_CFGR_SWS_PLL);
}

static volatile uint32_t ms;
void SysTick_Handler(void) { ms++; }

int main(void)
{
    SystemClock_HSI_100MHz();
    SystemCoreClockUpdate();

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODER13) | GPIO_MODER_MODER13_0;
    SysTick_Config(SystemCoreClock / 1000u);

    uint32_t next = 0;
    for (;;) {
        if ((int32_t)(ms - next) >= 0) {
            next += 500u;
            GPIOC->ODR ^= GPIO_ODR_OD13;
        }
    }
}
