# STM32L4: IWDG in Stop mode and under the debugger

Article: [STM32L4: IWDG Resets in Stop/Standby and While Debugging — DBGMCU Freeze Bits vs FLASH_OPTR](https://blog.carrese.eu/articles/2026-12-15-stm32l4-iwdg-reset-stop-standby-debug-freeze/)

The IWDG has two unrelated freeze mechanisms: `DBGMCU_APB1FZR1.DBG_IWDG_STOP` (core halted by the
debugger, 1 = frozen) and `FLASH_OPTR.IWDG_STOP` / `IWDG_STDBY` (Stop / Standby, 0 = frozen).
The example reads both with the article's `wdg_read_state()`, starts the IWDG with a 1 s timeout,
and enters Stop 1 with the user button as the only wake-up source.

| | |
|---|---|
| MCU / board | STM32L476 (Nucleo-L476RG), 4 MHz MSI |
| LED (LD2, PA5) | 5 Hz blinking for 3 s at start; then, after a reset caused by the IWDG in Stop: triple blink + pause; after a wake-up with B1: 2 Hz blinking |
| Debugger | `wdg_state` (live freeze configuration), `result.csr`, `result.iwdg_reset_in_stop`, `result.woke_by_button` |
| Status | builds in CI, not tested on hardware |

Expected result with the factory option bytes (`IWDG_STOP = 1`, counter running in Stop): about
1 s after entering Stop the board resets, and the next boot reports "IWDG reset in Stop" and stays
in Run, feeding the watchdog (no reset loop). With `IWDG_STOP = 0` the board sleeps until B1 is
pressed. A marker in `.noinit` SRAM, which survives an IWDG reset, tells an IWDG reset in Stop from
any other IWDG reset.

Recoverability: the IWDG is fed during a 3 s start window before Stop is entered, and
the SWD link is lost in Stop (`DBG_STOP` is not set). To reflash, reset the board and connect
within the first 3 s, or use "connect under reset".

In Debug builds the article's debug freeze (`DBGMCU->APB1FZR1 |= DBGMCU_APB1FZR1_DBG_IWDG_STOP`)
is compiled in (`#ifdef DEBUG`); Release builds leave it out.

## Option bytes

The article's `wdg_option_bytes_ensure_frozen()` writes `FLASH_OPTR` and resets the MCU. It is
compiled **only if `I_UNDERSTAND_THIS_IS_IRREVERSIBLE` is defined**, which no build here does.
It changes only `IWDG_STOP` and `IWDG_STDBY` (not RDP, BOR or the boot configuration), but an option-byte
write is a flash operation with limited endurance, so read the article and the
reference manual first. This repository has no L4 HAL, so `hal_shim.h` provides the few HAL names
that function uses, implemented on registers (BOARD change).

## Notes on the article

No errors found. Checked against the CMSIS headers of L476, G474 and U575: `FLASH_OPTR_IWDG_SW`,
`IWDG_STOP`, `IWDG_STDBY` are bits 16, 17, 18 in all three, `DBGMCU_APB1FZR1_DBG_IWDG_STOP` is
bit 12 and `DBGMCU` base + 8 is `APB1FZR1`; the 32.768 s maximum timeout and the 1 s / reload 3999
example are correct arithmetic. The HAL constant values (`OB_IWDG_STOP_FREEZE`, etc.) and the RM0394
section numbers could not be checked here: the L4 HAL and the manual are not part of this repository.
