# PWM glitches when ARR/CCR change on a running timer

Article: [STM32 PWM Glitch When Changing Period or Duty: ARPE, OCxPE and Atomic ARR/CCR Updates](https://carrese.eu/blog/articles/2026-12-18-stm32-pwm-glitch-arr-ccr-preload/)

TIM3_CH1 (PA6) outputs 1 kHz PWM from a 1 MHz counter clock. `main()` keeps switching between two
valid settings, A (1000 µs period, 800 µs pulse) and B (500 µs, 250 µs), with prime-ish delays.
The chip checks its own output: PA6 is read back by EXTI line 6 (the pad input works while the pin
is in AF mode), the ISR timestamps both edges with `DWT->CYCCNT`, and every period or pulse width
that is not one of the four valid values is counted. No wire is needed.

| Build | What it does | Expected |
|---|---|---|
| `pwm-preload-glitch-bug` | article's init, no preload, ARR/CCR1 written directly | bad periods and widths within a second (runt pulses, 65 536-tick stalls) |
| `pwm-preload-glitch-preload` | ARPE + OC1PE set, ARR and CCR1 still written one after the other | rare bad values (the write pair straddles an update event); can take seconds to minutes |
| `pwm-preload-glitch` | ARPE + OC1PE set, `pwm_set()` with UDIS (the fix) | zero |

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI, PWM on PA6 |
| LED (PC13) | blinking = no bad period/width so far; steady on = at least one |
| Debugger | `result.edges`, `result.bad_period`, `result.bad_width`, last bad values in CPU cycles (16 per µs) |
| Status | builds in CI, not tested on hardware |

The article's `glitch_test()` is kept as it is; it is not called by default because its four
independent writes include CCR > ARR (100 % output on purpose), which the monitor counts as bad.
Build with `-DARTICLE_STRESS` (add it to `DEFINES` in `CMakeLists.txt`) to run it under a scope.

Changes from the article's code, all marked in `main.c`: F401 header, `APB1ENR` instead of
`APB1ENR1` (the article mentions this), PA6 AF2 setup. The article's "Enable both preloads" lines
run right after the init, as in the article's order. The static guard from "Verifying the fix"
is an `assert()` in the preload builds.

Nothing here touches flash, option bytes or low-power modes; the board stays recoverable.

## Notes on the article

No errors found in the code or the register description. Checked: ARPE is CR1 bit 7, OC1PE is
CCMR1 bit 3, UDIS is CR1 bit 1; the 65 536-tick stall arithmetic; `HAL_TIM_PWM_ConfigChannel()`
setting `OC1PE` (confirmed in the F4 HAL). One point worth knowing when you use the first fix
option ("write from the update event"): values written in the update ISR take effect at the next
update event, one period later.
