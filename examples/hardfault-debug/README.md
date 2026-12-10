# HardFault capture on Cortex-M4: naked handler, stacked frame, CFSR/HFSR/BFAR

Article: [STM32 HardFault debugging: reading Cortex-M fault registers without a debugger](https://blog.carrese.eu/articles/2026-06-22-stm32-hardfault-debug-register-level/)

The article's naked `HardFault_Handler` and `hard_fault_capture()` are used as they are; `printf()` is
redirected to a polled USART2 transmitter. Nothing faults by default. `FAULT_TEST` (a define in
`CMakeLists.txt`, default 0) selects one fault raised on purpose after the start-up message. After the
dump the handler spins and lights the LED; a reset restarts the program, so the board stays recoverable.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI |
| Wiring | USB-serial adapter RX → PA2 (USART2 TX), GND; 115200 8N1 |
| FAULT_TEST | 0 none (slow LED blink), 1 read from reserved address 0x30000000 (precise BusFault, BFAR set), 2 divide by zero, 3 unaligned word access, 4 undefined instruction |
| Check | with 1: `CFSR 0x00008200`, `HFSR FORCED=1`, `BFAR 0x30000000`, LED solid on. With 2-4: `CFSR` bits in the UsageFault half (`0x02000000`, `0x01000000`, `0x00010000`) |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes; the explanation is kept here.

- CFSR layout: MMFSR is bits 7:0, BFSR bits 15:8, UFSR bits 31:16 (ARMv7-M ARM B3.2.15; the table had the first and last swapped).
- The stack is selected by bit 2 of EXC_RETURN (`tst` with #4), and the IT block is `ite eq`; `itte` does not assemble with two conditional instructions.
- The stacked LR is the link register at the time of the fault, not EXC_RETURN.

Other notes:

- Address 0 does not fault on the F401 (it aliases flash/boot memory), so a NULL read just works; the test uses 0x30000000.
- Divide-by-zero and unaligned access only fault when `CCR.DIV_0_TRP` / `CCR.UNALIGN_TRP` are set; the self-test sets them.
- With the configurable fault handlers enabled in `SHCSR` (checklist in the article) the fault is not escalated, `HFSR.FORCED` stays 0 and the handler must also be installed for BusFault/UsageFault/MemManage. Define `FAULT_ENABLE_CONFIGURABLE` to try it (aliases to the same handler).
