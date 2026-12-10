# STM32U5 Stop 2 from FreeRTOS tickless idle, with wake-up time measurement

Article: [STM32U5 STOP2 with FreeRTOS: Treat Wake-up Time as a Firmware Budget](https://blog.carrese.eu/articles/2026-05-28-stm32u5-stop2-freertos-wakeup-budget/)

The article's `vPortSuppressTicksAndSleep()` (low-power lock, minimum idle time, race check,
trace GPIO, Stop 2 entry, clock restore) runs on FreeRTOS V11.1.0 (Cortex-M33 port without
TrustZone, `ARM_CM33_NTZ`, heap_4; fetched by `tools/fetch-cmsis.sh`). The article leaves out the
wake timer, the tick accounting and the measurement, so they are added here:

- wake source 1: LPTIM1 on LSI (runs in Stop 2), compare value = the idle time the kernel expects
- wake source 2: user button B1 (PC13, EXTI line 13, rising edge), the article's "tamper" input
- `sensor_task` every 500 ms, holding the low-power lock for a 40 ms "conversion"
- `stats` (debugger): number of Stop 2 entries, timer/button wakes, wake-up latency (compare
  match to first instruction after WFI) and scheduling latency (compare match to the first line
  of the task), both in LPTIM ticks (about 31 us each)

| | |
|---|---|
| MCU / board | STM32U575 on NUCLEO-U575ZI-Q (TrustZone disabled, the factory default), MSIS 4 MHz |
| Check | LD2 (blue, PB7) is on while in Stop 2 (most of every 500 ms), LD1 (green, PC7) lights for 40 ms per cycle. `stats.timer_wakes` grows; pressing B1 increments `stats.button_wakes` and `stats.tamper_count` |
| Measure | build with `-DSTOP2_DEBUG=0` (CMake `DEFINES`), power from the board without the debugger, probe PB7 with a logic analyser and the current on IDD (JP) |
| Status | builds in CI, not tested on hardware |

## Notes on the article

Not changed in the article: it calls its code a "minimal shape" and the points below are what
that shape leaves open.

- `board_prepare_for_stop2()` is called without the idle time, so nothing arms a wake-up for the
  time the kernel expects to sleep. Here it takes `expected_idle_ticks` (marked `FIX:`).
- After the wake-up the kernel must be told how long it slept (`vTaskStepTick()`), otherwise its
  tick count falls behind; and the tick must be restarted so a task whose delay expired is released.
  `board_restore_after_stop2()` does both. The `vTaskStepTick()` value must not exceed
  expected idle ticks minus one.
- `HAL_SuspendTick()`/`HAL_ResumeTick()` act on SysTick. With FreeRTOS, SysTick is also the kernel
  tick, so the two uses must not fight over it (a HAL project normally moves the HAL tick to a TIM).
- The article's entry is `HAL_PWREx_EnterSTOP2Mode()`; this example writes the equivalent registers
  (PWR_CR1.LPMS = 010, SCB.SCR.SLEEPDEEP, WFI; RM0456 "Stop 2 mode") so no HAL is needed. The wake
  clock is MSIS (RCC_CFGR1.STOPWUCK = 0, lowest wake-up time); STOPWUCK = 1 selects HSI16. With a PLL
  as SYSCLK, `SystemClock_Config()` has to rebuild it after every wake-up, and that time counts in the budget.
- Entering Stop 2 with a debugger attached changes behaviour; by default the example sets
  DBGMCU_CR.DBG_STOP so debugging keeps working, which keeps clocks running and raises current.

## Notes on the example

- BOARD: LD1 = PC7, LD2 = PB7, B1 = PC13 on the NUCLEO-U575ZI-Q. HAL calls used by the article are
  provided by a small local `stm32u5xx_hal.h`, so the article's code is unchanged.
- LSI is about 32 kHz with several percent tolerance, so the time given back to the kernel is only as
  good as that; use LSE (32.768 kHz on the Nucleo) for accurate tickless time. Timer wake is
  limited to 1.9 s per sleep (16-bit counter).
- The LPTIM on this device is the newer one (CCR1/DIER/CC1IF registers, `CCMR1.CC1E` set for
  output-compare mode); its register synchronisation (CMP1OK, DIEROK) is waited for with a bounded
  loop. Not tested on hardware: if no wake-ups happen, check this first.
- Left out: GPIO low-power pin table, RTC wake-up (LPTIM does the same job here), Stop 2 current
  figures. A fault or failed assert blinks and resets (NRST always works).
