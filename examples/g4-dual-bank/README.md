# Dual-bank flash on the STM32G474: program Bank 2, swap the banks

Article: [STM32 Flash Dual Bank Mode: Enabling Bank Swap for Safe OTA Updates on G4, L4 and U5](https://blog.carrese.eu/articles/2026-06-13-stm32-dual-bank-flash-swap-ota/)

The firmware is linked into Bank 1 only (`g474-bank1.ld`, 256 KB), so Bank 2 (0x08040000, 256 KB) holds
no code. The program decodes `FLASH_OPTR` (DBANK, BFB2) and `SYSCFG_MEMRMP.FB_MODE`, runs the article's
`ota_program_bank2()` (corrected) to erase Bank 2 and program a 64-byte test image with a CRC-32, then
swaps the two banks **at run time** with `SYSCFG_MEMRMP.FB_MODE` from a function that runs in SRAM, reads
the word at 0x08000000 and 0x08040000 in the swapped state, and swaps back. No option byte is changed:
`FB_MODE` is volatile and a reset restores the normal mapping.

| | |
|---|---|
| MCU / board | STM32G474RE, Nucleo-G474RE (512 KB flash, DBANK = 1 as shipped), 16 MHz HSI |
| I/O | LD2 = PA5 |
| Check | LD2 blinking fast: the swap test passed (`result` = 1: after the swap 0x08000000 reads the test image's first word 0x20017FF0 and 0x08040000 reads Bank 1's first word). Solid on: failed (`result` = 2, see `info`, `info.ota_rc` is -1/-2/-3 for erase / program / CRC errors). Slow blink: single-bank device (DBANK = 0), nothing is touched (`result` = 3) |
| Status | builds in CI, not tested on hardware |

**Bank 2 is erased by every run.** Do not use this example on a board where you keep something in
0x08040000-0x0807FFFF.

## Safety

The persistent swap (`bank_swap()`: toggle the `BFB2` option byte, `OBL_LAUNCH`) and the failsafe
rollback that calls it are compiled as such only if `I_UNDERSTAND_THIS_IS_IRREVERSIBLE` is defined,
which no CMake target does. In the default build `bank_swap()` only sets a variable. If you enable it,
the board resets and boots from Bank 2, i.e. from the 64-byte test image, which is not a program: the
MCU will fault. Recover with a debugger connecting under reset and restoring `BFB2` (or with STM32CubeProgrammer
option bytes); the board is not bricked, but you must know how to do this. Use it only with a real image
in Bank 2.

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes (RM0440 flash and SYSCFG chapters; RM0351 for L4):

- G4/L4 have no `FLASH_OPTCR`, `BKSEL` or `FB_MODE` option bit (those are F4/F7/H7 names, or something else
  entirely). Dual-bank mode is the `DBANK` option bit on the G4 (set by default on the G474, so the "single
  bank default" layout was wrong for it) and on L4+/U5; the L47x/L48x 1 MB parts are always dual-bank and
  have no `DBANK`. The persistent boot-bank choice is the `BFB2` option bit on G4/L4 (`SWAP_BANK` on the U5).
  `SYSCFG_MEMRMP.FB_MODE` swaps the banks immediately but is cleared by reset, and the code that sets it must
  run from SRAM.
- Option bytes are reloaded with `FLASH_CR_OBL_LAUNCH`, not by a plain system reset.
- G474 example: the erase loop wrote `PNB` without `BKER`, so it erased pages 0-63 of **Bank 1** (the running
  code) instead of Bank 2, and only 64 of the 128 pages; `FLASH_SR_PGPERR` does not exist on the G4
  (`PROGERR`); the final `FLASH_OPTCR` swap request became `bank_swap()`.

## Notes on the article (not changed)

- The failsafe snippet uses `RTC->BKP0R`; on the G4 the backup registers are `TAMP->BKP0R` (RTC on L4). The
  example uses TAMP (and needs `RTCAPBEN` and `PWR_CR1.DBP`). `bank_swap()` was undefined in the article.
- The G4 flash is programmed in 64-bit double words. The article's 32-bit writes work only as aligned
  pairs written back to back, and the length must be a multiple of 8. The status flags are not cleared before
  the operation in the article's function; the example clears them first.
- "The hardware guarantees that if the swap was in progress and power failed, the device boots from whichever bank
  was valid before": I could not find this guarantee in RM0440 for BFB2; I would not rely on it.
- The meta descriptions of the page still mention the swap "via FLASH_OPTCR".
- Not demonstrated: running an image from Bank 2 after a swap (needs a real second image linked at 0x08000000
  with the right vector table), and the bootloader/two-stage flow of the article.
