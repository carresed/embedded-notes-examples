# Unaligned 64-bit access: why a cast packed-struct parser faults on LDRD

Article: [Cortex-M Unaligned Access Faults: Why a Cast Packed-Struct Parser Crashes on LDRD, and How to Fix It](https://blog.carrese.eu/articles/2026-12-04-cortex-m-unaligned-access-ldrd-packed-struct-fault/)

A 64-bit field sits at an odd offset in a byte buffer, as in a packed wire format. Reading it with
`memcpy` works; reading it through a `uint64_t *` cast makes GCC emit `LDRD`, which faults on an
unaligned address on Cortex-M3/M4/M7 whatever `SCB->CCR.UNALIGN_TRP` says. The UsageFault handler
records `CFSR` and the faulting PC in a `.noinit` block.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI |
| LED (PC13) | 3 slow blinks = `memcpy` read OK; then fast blinking = UsageFault with `CFSR.UNALIGNED` (expected) |
| Debugger | `fault_log.cfsr` has bit 24 set, `fault_log.pc` points at the `ldrd` in `read_u64_cast` |
| Status | builds in CI, not tested on hardware |

Check the instruction yourself: `arm-none-eabi-objdump -d build/Debug/bin/unaligned-ldrd.elf`
and look at `read_u64_cast`.
