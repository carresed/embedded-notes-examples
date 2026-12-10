# STM32 Clock Security System: HSE failure and fallback to HSI

Article: [STM32 Clock Security System (CSS): Detecting and Recovering from HSE Failure](https://blog.carrese.eu/articles/2026-06-16-stm32-clock-security-system-css/)

The program runs at 84 MHz from HSE + PLL, turns CSS on and blinks the LED every 500 ms from
SysTick. If the crystal stops, the hardware switches to HSI, raises the NMI, and the article's
handler clears CSSF, switches the PLL off, sets 0 wait states, reprograms USART2 and SysTick
for 16 MHz and sets `css_triggered`. The LED then blinks every 100 ms and USART2 TX (PA2,
115200 8N1) prints `CSS: running on HSI`; at start it prints `HSE ok`.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill, 25 MHz HSE) |
| Targets | `css-hse-failure` (real failure needed), `css-hse-failure-nmitest` (software-pended NMI after 3 s) |
| Check | `css-hse-failure`: slow blink (500 ms), after the crystal is stopped fast blink (100 ms), serial message, debugger `css_triggered` = 1, `SystemCoreClock` = 16000000. `css-hse-failure-nmitest`: slow blink for 3 s, then LED steady on and `NMI test: pass` on USART2 |
| Status | builds in CI, not tested on hardware |

## Producing the failure

The oscillator has to really stop, so this cannot be done from software, and the example does not
try. In the NMI test the handler is entered with CSSF clear, which checks the handler logic but not
the hardware switch. For the real test, with the board powered and running `css-hse-failure`:
briefly short OSC_IN (PH0) to ground through a 1 kOhm resistor, or touch the crystal pins with a
grounded probe through a resistor. Never short the pins directly and keep your hands off the
board's supply pins. The board recovers with a reset.

## Notes on the article (corrected on 2026-12-10)

The article now has the fixes below. The explanation is kept here.

1. **PLLCFGR.** The practical example wrote `(8 << 24)` for PLLM and `(4 << 28)` for PLLQ. PLLM is
   bits 5:0, PLLQ is bits 27:24 and bits 31:28 are reserved (RM0368, RCC_PLLCFGR). PLLSRC (bit 22)
   was not set, so the PLL would have used HSI. The Italian copy had the same fields. The English
   copy also kept a first attempt and several "Wait, that's wrong" comments. `blackpill_clock.h`
   uses the correct fields with M = 25 for the Black Pill; the article assumes an 8 MHz crystal.
2. **APB1 prescaler.** At 84 MHz APB1 must be divided by 2 (42 MHz maximum). The article did not set it,
   and the USART2 baud rate after the fallback, `16000000 / 115200`, ignored that APB1 is still HCLK / 2
   (8 MHz on HSI), so it is now `8000000 / 115200`.
3. **Flash latency.** `FLASH_ACR_LATENCY_0` is 1 wait state, not 0 as the comment said. At 16 MHz
   0 wait states are enough (up to 30 MHz at 2.7-3.6 V), so the handlers now clear the field.

Not changed in the article:

* `main()` waits for HSERDY without timeout and uses 5 wait states at 84 MHz; 2 are enough at
  2.7-3.6 V (RM0368), 5 is only slower.
* The example's handler tests CSSF first and returns for any other NMI source, otherwise the
  software NMI test would zero the flash latency at 84 MHz. The article's handler assumes CSS is
  the only NMI source.
* Per RM0368 the CSS detector is disabled by hardware when it fires and the PLL (driven by HSE) is
  switched off with it; the handler's explicit clearing is harmless. The handler also clears
  CSSF by writing `CIR = CSSC`, which zeroes the RCC interrupt enable bits (unused here).
