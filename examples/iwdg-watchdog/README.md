# IWDG watchdog: configuration, debug freeze and reset cause

Article: [STM32 IWDG Watchdog: Silent Reset Prevention in Production Firmware](https://blog.carrese.eu/articles/2026-06-15-stm32-iwdg-watchdog-production/)

The article's `IWDG_Init()` / `IWDG_Feed()` with a 3 s timeout, the DBGMCU freeze of the IWDG while
the debugger halts the core, and `store_reset_cause()` (RCC_CSR flags saved in an RTC backup
register). The FreeRTOS and the multi-subsystem examples need a RTOS and peripherals and are not
included.

| | |
|---|---|
| MCU / board | STM32F401 (WeAct Black Pill), 16 MHz HSI |
| I/O | LED PC13 (active low) |
| Check | After reset: 1 slow blink, ~2.5 s of toggling, then the firmware hangs; ~3 s later the IWDG resets the MCU: 3 fast blinks and normal toggling from then on. `reset_cause` = 1 (and `RTC->BKP0R` low byte = 1) after the watchdog reset |
| Status | builds in CI, not tested on hardware |

## Board safety

The demo is meant to leave the board recoverable: the IWDG is frozen while the debugger halts the
core (`DBGMCU->APB1FZ`), the timeout is 3 s, and the intentional hang happens only when the
previous reset was not a watchdog reset, so there is no reset loop. The IWDG cannot be stopped
once started, but it is fed continuously except during the one intentional hang. If a connection fails,
hold NRST (connect under reset) or use the BOOT0 DFU mode.

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes:

- G4/U5 debug freeze: the register is `DBGMCU->APB1FZR1` (bit 12), not `APB1FZ` (RM0440 / RM0456);
  `APB1FZ` is the STM32F4 name.
- `store_reset_cause()` wrote `PWR->CR` without enabling the PWR clock (`RCC_APB1ENR_PWREN`), so the
  DBP write is not guaranteed to take effect (RM0368, PWR / backup domain access).
- The "Important" box claimed RCC_CSR is write-protected unless the LSI is on. It is not: RCC_CSR
  flags are cleared with RMVF at any time (RM0368, RCC_CSR); `LSION` is only another bit of the
  register (the IWDG start forces the LSI on).

## Notes on the article (not changed)

- The F4 IWDG has no window register (WINR) and no early-warning interrupt; both exist only on
  later families (G4, U5, ...). The article's register table and comparison list WINR generically.
- LSI range on the F401 is 17-47 kHz (typical 32 kHz, datasheet), wider than the 30-50 kHz quoted:
  with 17 kHz the "3 s" timeout becomes about 7 s, with 47 kHz about 2.6 s.
- In the FreeRTOS watchdog task, `ulTaskNotifyTake()` with a timeout returns on timeout too and the
  code then calls `IWDG_Feed()` anyway; a single notification from any task is also enough. To
  supervise all tasks, check the return value and use one bit per task (event group or
  notification bits) and feed only when all are set.
- In the "checkpoint" main loop the final `__WFI()` sleeps until an interrupt; without a
  periodic interrupt (SysTick) the loop never runs again and the IWDG fires.
