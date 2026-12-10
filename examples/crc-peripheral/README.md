# Hardware CRC unit vs software CRC-32 on the STM32F401

Article: [STM32 CRC Peripheral: Hardware Checksum for Data Integrity, Bootloader Verification, and Communication](https://blog.carrese.eu/articles/2026-07-06-stm32-crc-peripheral-hardware-checksum/)

The F401 CRC unit is CRC-32/MPEG-2 (RM0368: polynomial 0x04C11DB7, initial value 0xFFFFFFFF, 32-bit
writes, no reflection, no output XOR). The program computes a CRC over 1 KB of pseudo-random data with
the hardware and compares it with software references, including the standard CRC-32 (zlib/Ethernet).

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI, no extra hardware |
| Check | LED PC13 fast blink = all checks passed; solid on = a check failed. Debugger: `failed_mask` (bit 0 one-shot, 1 "XOR only" differs from standard, 2 standard CRC-32 via `__RBIT`, 3 streaming, 4 IDR) and `hw_std`/`sw_std`, `hw_mpeg2`/`sw_mpeg2` |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes; the explanation is kept here.

- XOR with 0xFFFFFFFF alone does not turn the F4 result into the standard CRC-32. CRC-32/MPEG-2 and CRC-32/ISO-HDLC differ also in bit order (the standard one is reflected). With the F4 unit, feed `__RBIT(word)` for every little-endian word and return `__RBIT(CRC->DR) ^ 0xFFFFFFFF`. The example checks this against a bitwise software CRC-32 and the usual check value 0xCBF43926 for "123456789" (software, 9 bytes: the hardware works on whole words).
- The F401 has three registers (DR, IDR, CR); CRC_INIT/CRC_POL and the REV_IN/REV_OUT bits exist only on the newer (rev. V2) units, and there is no output-XOR register nor `CRC_CFG`. Writes to DR are 32-bit on the F4.
- `__builtin_arm_crc32w` is the ARMv8 CRC32 instruction; it does not exist on Cortex-M4/M7.

Not changed in the article: the one-shot example reads from 0x08040000, which is past the end of flash on a 256 KB F401xC (it exists on the 512 KB F401xE); the "RM0399" reference is the H745/H755 manual, the G4 one is RM0440; the cycle counts are rough (the F4 unit needs 4 AHB cycles per word); the input length must be a multiple of 4 bytes to use word writes.
