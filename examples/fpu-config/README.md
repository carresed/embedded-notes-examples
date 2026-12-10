# FPU at register level: CPACR, NOCP fault, lazy stacking, FPSCR

Article: [STM32 FPU Configuration at Register Level: Enabling, Lazy Stacking, and Hard Fault Pitfalls](https://blog.carrese.eu/articles/2026-06-18-stm32-fpu-configuration-register-level/)

Self-test of the article's FPU code, with no extra hardware: the CPACR enable sequence, a deliberate NOCP UsageFault
(FPU switched off, one float instruction, the handler checks `UFSR.NOCP`, re-enables the FPU and returns so the
instruction is retried), a float multiply, a SysTick ISR that uses floats while `main()` accumulates floats (with lazy
stacking on and off), and `FPSCR.FZ` with a subnormal operand. The fault is raised only inside the test, is handled,
and a reset always recovers the board.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI, `-mfloat-abi=hard -mfpu=fpv4-sp-d16` (set for all F4 examples) |
| Check | LED PC13 on = all checks passed, fast blinking = failed (bit mask in `fail_mask`, also `cpacr`, `fpccr`, `fpdscr`) |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes. The explanation is kept here.

- CP10 and CP11 are CPACR bits [21:20] and [23:22] (RM0368 / PM0214, CPACR). The article wrote `(3UL << 10) | (3UL << 11)`,
  which sets bits 10 to 12 and leaves the FPU disabled. The right value is `(3UL << 20) | (3UL << 22)` (the CMSIS template
  writes `3UL << 10*2 | 3UL << 11*2`). The bit diagram and "lower 10 bits" text were wrong the same way.
- FPSCR is not memory-mapped; 0xE000EF3C is FPDSCR (the default FPSCR value on exception entry). FPSCR is read and
  written with `VMRS`/`VMSR`, i.e. `__get_FPSCR()`/`__set_FPSCR()`; the snippet `FPSCR |= ...` does not compile.
- `FPCCR->FPCCR` does not exist in CMSIS: it is `FPU->FPCCR`. MONRDY is bit 8, not 27, and is not needed for lazy
  stacking.
- The hardware stacks S0-S15, FPSCR and a reserved word (72 bytes on top of the 8-word basic frame), not S0-S31 plus
  FPSCR (136 bytes); S16-S31 are callee-saved.
- With `-mfloat-abi=softfp` floats are passed in core registers, like `soft`; only `hard` uses S0-S15 for arguments.
- A failed lazy save is reported as `CFSR.LSPERR` (BusFault) or `MLSPERR` (MemManage), not `INVSTATE`.
- Not changed, only noted: linking `hard` and `softfp` objects fails with an ABI error from the linker rather than
  "silently corrupting" arguments; the power figure of 0.9-1.5 mW and the 30-cycle subnormal stall are not sourced;
  `configUSE_TASK_FPU_SUPPORT` is not an option of the Cortex-M4F FreeRTOS port (it saves the FPU context itself); FZ/DN
  set in thread mode do not apply in exceptions, which start from FPDSCR; the practical example defines its own
  `SystemInit()`, which collides with the CMSIS one in a real project, and targets the F4-Discovery LED (PD12).
- BOARD: LED PC13 on the Black Pill instead of PD12; the example keeps the CMSIS `SystemInit()`.
