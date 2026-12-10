# STM32F411 from HSI to 100 MHz: PLL and flash latency

Article: [STM32 RCC Configuration: HSE, PLL, and Flash Latency from Registers](https://blog.carrese.eu/articles/2026-05-31-stm32-rcc-pll-flash-latency/)

The article's practical example: HSI 16 MHz / 8 × 100 / 2 = 100 MHz on an STM32F411, 3 flash
wait states, APB1 at 50 MHz.

| | |
|---|---|
| MCU / board | STM32F411 (Black Pill F411) |
| Check | LED (PC13) toggles every 500 ms · debugger: `SystemCoreClock` = 100000000 |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The article now has all the fixes below (voltage scale 1, PLLP, 2 wait states at 84 MHz, PLLQ).
The explanation is kept here.

1. **Voltage scale 1 (missing in the original).** The F411 leaves reset in voltage scale 2, specified up to
   84 MHz; 100 MHz needs scale 1, selected in `PWR_CR.VOS` before the PLL is enabled (RM0383,
   PWR section). The example sets it first, marked `FIX`.
2. **PLLP in the step-by-step part.** The 84 MHz walkthrough wrote
   `(0 << RCC_PLLCFGR_PLLP_Pos) // P = 4 (0b00 maps to P=4)`. Code 00 is divide by **2**
   (00 = /2, 01 = /4, 10 = /6, 11 = /8), so that configuration gives 168 MHz on an F401.
   The F411 example, which uses 00 for /2, is correct.
3. **Flash latency for 84 MHz.** The walkthrough uses 5 wait states for 84 MHz (2 are enough on
   the F401 at 2.7–3.6 V); the "client project" table uses 3. Neither is unsafe, but they
   disagree. Both now say 2.
4. **PLLQ.** Both PLL writes left PLLQ = 0, which the reference manual lists as a wrong
   configuration (valid range 2–15). It only matters if the 48 MHz clock (USB, SDIO, RNG) is
   used.
