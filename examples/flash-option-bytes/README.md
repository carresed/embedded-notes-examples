# Flash option bytes on the STM32F401: read-only inspection

Article: [STM32 Flash Option Bytes: RDP Levels, BOR Configuration, Boot Modes, and OTP Programming at Register Level](https://blog.carrese.eu/articles/2026-06-21-stm32-flash-option-bytes-rdp-otp/)

This example only **reads** the option bytes (`FLASH->OPTCR`) and the OTP area of the F401 and
decodes them: RDP level, BOR level (F4 encoding), watchdog/reset user bits, write-protected sectors,
OTP blocks and their lock bytes. Nothing is programmed in the default build.

| | |
|---|---|
| MCU / board | STM32F401 (WeAct Black Pill), 16 MHz HSI |
| I/O | LED PC13 (active low); USART1 TX = PA9, 115200 8N1 (optional USB-serial adapter) |
| Check | LED: RDP level + 1 blinks (1 blink on a fresh board). Serial or debugger (`ob`, `otp_used_blocks`): decoded values; a fresh board shows `OPTCR = 0x0FFFAAED`-like value, RDP 0xAA level 0, nothing protected, OTP blank |
| Status | builds in CI, not tested on hardware |

## Safety

The article's programming code is compiled only if `I_UNDERSTAND_THIS_IS_IRREVERSIBLE` is defined,
which no CMake target does. It sets **RDP level 1** (debugger access to flash is blocked; going back
to level 0 mass-erases the whole flash, so the firmware must be reflashed). Even behind the macro,
this example does not implement RDP level 2 (permanent), OTP writes, write protection, BOR changes or
boot configuration. Do not enable it on a board you cannot reflash through the system bootloader.

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes (RM0368 FLASH_OPTCR; RM0440 / RM0351 for G4 / L4):

- F4 RDP snippet: `while (!(FLASH->SR & FLASH_SR_BSY));` waits for BSY to be set, so it never
  returns on an idle flash. It must be `while (FLASH->SR & FLASH_SR_BSY);`.
- F4 BOR_LEV encoding is inverted: 00 = level 3 (2.70-3.60 V), 01 = level 2 (2.40-2.70 V),
  10 = level 1 (2.10-2.40 V), 11 = off. The F4 has three levels, not four. The snippet "BOR level 2"
  used code 2, which is level 1; the table's thresholds did not match the manual. On L4 level 0 is
  about 1.7 V (BOR is always on) and the levels are about 1.7 / 2.0 / 2.2 / 2.5 / 2.8 V, so the
  table's L4 column was shifted by one row.
- F4 write protection: `FLASH_OPTCR_WRP_Msk` does not exist; the field is `nWRP` (bits 27:16 of
  OPTCR) and it is active low (0 = protected). The snippet cleared all nWRP bits first (protecting
  every sector) and then set bits 0-3, i.e. it left sectors 0-3 unprotected.
- The F4 has no `nBOOT0` option bit (BOOT0 is always read from the pin). On G4 (and other families
  with the bit), BOOT0 comes from the option bit when `nSWBOOT0 = 0`, and `BOOT0 = !nBOOT0`, so the
  pin is ignored with nSWBOOT0 = 0 and nBOOT0 = 1. The article's code set nSWBOOT0 (which selects the
  pin) and the prose said the opposite. `nBOOT0`/`nSWBOOT0` do not exist on the L476 either.
- `FLASH_WRP1AR_WRP1A_EN` does not exist: the WRP area is active when START <= END.
- On L4/G4 a plain system reset does not reload the option bytes; set `FLASH_CR_OBL_LAUNCH`, which
  loads them and resets the MCU.

## Notes on the article (not changed)

- OTP on F4: 512 bytes (16 blocks of 32 bytes) at 0x1FFF7800, lock bytes at 0x1FFF7A00 (one per
  block, program 0x00 to lock) - this is what the example reads. The article's OTP code is for
  L4/G4: it writes 32-bit words directly, but flash programming on those families needs the flash
  unlocked (KEYR), `FLASH_CR_PG` and 64-bit double-word writes; the OTP base for the G4 is also
  0x1FFF7000, not 0x1FFF7200 as the comment says. I could not verify the per-word lock-byte
  scheme on L4/G4 and did not change it; it needs checking against RM0351 / RM0440 before use.
- The client story says the Level 0 -> Level 1 change triggers a mass erase that cleared the OTP.
  The mass erase happens when going from level 1 back to level 0, and it does not erase the OTP
  area. Davide may want to review that anecdote.
- Option byte loading on F4: the article says a system reset is needed after OPTSTRT; this was not
  verified here.
