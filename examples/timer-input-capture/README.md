# Timer input capture: frequency and duty cycle

Article: [STM32 Timer Input Capture: Measuring Frequency and Duty Cycle at Register Level](https://blog.carrese.eu/articles/2026-06-01-stm32-timer-input-capture-frequency-duty-cycle/)

TIM2 channels 1 and 2 both look at the same pin (PA0): CH1 captures the rising edge, CH2 the
falling edge, and the ISR turns the two timestamps into period, high time, frequency and duty
cycle. A second timer (TIM4) generates the article's servo signal so the example measures
something without extra hardware.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 84 MHz, timer clock 84 MHz → 1 MHz tick |
| Wiring | jumper PB6 (TIM4_CH1 test signal) → PA0 (TIM2_CH1 input) |
| Check | debugger: `result` = 20000 ticks, 1500 ticks, 50.0 Hz, 7.5 % · LED (PC13) on = within 1 % |
| Status | builds in CI, not tested on hardware |

PA0 is also the K0 button of the Black Pill; the push-pull output of PB6 overrides the button's
pull-up, so no change is needed.

## Notes on the article (corrected on 2026-12-10)

The article now has this fix. The explanation is kept here.

1. **IC2 mapping.** The dual-channel setup wrote `TIM_CCMR1_CC2S_0` with the comment "IC2 on
   TI1". `CC2S = 01` maps IC2 to **TI2** (PA1 on TIM2); IC2 on TI1 is `CC2S = 10`
   (`TIM_CCMR1_CC2S_1`). With the original line the falling-edge capture never fires on PA0.
   Marked `FIX` in `main.c`.
2. **Filter values.** The input filter section had `ICF = 0b0011` as N = 4 (it is N = 8 at
   f_CK_INT) and `IC1F_2` (0b0100) as N = 8 (it is N = 6 at f_DTS/2). Only prose and comments;
   the example does not use the filter.

Left out: the single-channel version (the dual-channel code contains it) and the 32-bit
overflow extension with TIM3, which is a snippet and not a complete capture path. TIM2 is a
32-bit timer on the F4, so the example limits it to 16 bits with `ARR = 0xFFFF` as the article does.
