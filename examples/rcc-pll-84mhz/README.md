# RCC at register level: HSE → PLL → 84 MHz on the STM32F401

Article: [STM32 RCC Clock Configuration at Register Level: HSI, HSE, PLL, and System Clock Switching on STM32F4](https://blog.carrese.eu/articles/2026-06-12-stm32-rcc-clock-config-pll-register/)

`clock_init_84mhz()` follows the article's steps: HSE on, flash wait states, bus prescalers,
PLL, switch, CSS. The result is visible without instruments: the LED toggles every 500 ms from
SysTick, and MCO1 on PA8 outputs PLL / 4 = 21 MHz.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill, 25 MHz HSE) |
| Check | LED (PC13) toggles every 500 ms · PA8 = 21 MHz · debugger: `sws` = 2, `SystemCoreClock` = 84000000 |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The article now has the PLLP and flash latency fixes below. The explanation is kept here. Three lines differ from the article, each marked `FIX` in `main.c`:

1. **PLLP encoding.** The article wrote `(4 << RCC_PLLCFGR_PLLP_Pos)` for "P = 4". PLLP is a
   2-bit code (00 = /2, 01 = /4, 10 = /6, 11 = /8, RM0368 §6.3.2): 4 sets a reserved bit and
   leaves the code at 00, so the PLL divides by 2 and SYSCLK becomes 168 MHz, twice the F401
   maximum. Divide by 4 is `(1 << RCC_PLLCFGR_PLLP_Pos)`.
2. **Flash latency.** 84 MHz on the F401 needs 2 wait states at 2.7–3.6 V (RM0368, flash
   wait states table), not 5. Five is safe but slows every flash access.
3. **M = 25.** The Black Pill has a 25 MHz crystal; the article assumes an 8 MHz HSE (M = 8).
