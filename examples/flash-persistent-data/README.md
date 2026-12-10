# Persistent data in internal flash (F401, sector 5)

Article: [STM32 Flash Memory: Writing, Erasing, and Managing Persistent Data at Runtime](https://blog.carrese.eu/articles/2026-06-02-stm32-flash-memory-write-erase-persistent-data/)

The article's register-level unlock / word programming / sector erase on the STM32F401, used as an
append-only record log in sector 5 (0x08020000, 128 KB). A custom linker script
(`f401-data-sector.ld`) limits code to sectors 0-4, so the demo can never erase or overwrite code;
the write/erase helpers also refuse addresses outside the data sector. The G070 page-63
calibration example, the two-page EEPROM emulation sketch and the option-byte snippet are not
included (different MCU family / irreversible; see `flash-option-bytes` for the option bytes).

| | |
|---|---|
| MCU / board | STM32F401 (WeAct Black Pill), 16 MHz HSI |
| I/O | LED PC13 (active low) |
| Check | The LED blinks (boot counter % 10 + 1) times, pause, repeat. Press NRST or power-cycle: one more blink each time. Debugger: `boot_count`, `slot_index`, `flash_status` = 0 |
| Status | builds in CI, not tested on hardware |

Works on the F401xC (256 KB) and F401xE (512 KB): sector 5 is the last sector of the xC. The
erase of a full 128 KB sector (after 4096 boots) keeps the LED on for about 2 s; the CPU stalls
while the flash erases because code runs from the same flash. Erasing the board with the
programmer resets the counter; reflashing the program does not touch sector 5 unless the programmer
erases the whole chip (a full chip erase does).

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes:

- F4 programming needs `FLASH_CR_PSIZE` set to x32 for 32-bit writes (RM0368, FLASH_CR, PSIZE and
  the voltage/parallelism table); with the reset value (x8) a word write sets PGPERR. The article's
  snippets did not set it.
- The article said 8-bit writes are not supported; on F4 they are (PSIZE = x8, the reset value).
- Sector erase times: the article said 50-300 ms; the F401 datasheet lists about 250 ms typical for
  16 KB, 1.1 s for 64 KB and 2 s for 128 KB sectors (maximum values are about twice as long).
- Option bytes on F4 are programmed through `FLASH->OPTCR` (there is no `FLASH_CR_OPTPG` /
  `OPTSTRT` in `FLASH->CR`). The old snippet wrote 0xCC as "RDP level 1": 0xCC is level 2,
  which is irreversible. Level 1 is any value other than 0xAA and 0xCC.
- G070 calibration example: the last page of the 128 KB part is at 0x0801F800 (not 0x0803F800), the
  `0xCA1I` constant did not compile, and the 22-byte packed struct was not a multiple of the 8-byte
  programming unit of the G0 (the last word, with the checksum, was never written).
- Bootloader paragraph: with a 32 KB bootloader the application starts at sector 2 (0x08008000);
  sector 1 starts at 0x08004000.

## Notes on the article (not changed)

- The single-word example writes to 0x08040000, which does not exist on the 256 KB F401xC (the
  flash ends at 0x0803FFFF); it is sector 6 on the F401xE.
- "Sector 11 or 12 near the end of flash" does not exist on the F401 (sectors 0-5 on xC, 0-7 on xE).
- The "magic + checksum" power-loss argument holds only if the magic is written last; the article's
  calibration loop writes it first. The demo writes the magic last and treats a slot that is not
  completely blank as dirty.
- If the data cache is enabled (`FLASH_ACR_DCEN`), reset it (`DCRST`) after erasing or programming
  (RM0368); the demo leaves the caches off.
