# NVIC priority grouping: PRIGROUP, preempt priority and subpriority

Article: [STM32 NVIC Priority Grouping: Why Your Interrupt Preemption Is Not Working as Expected](https://blog.carrese.eu/articles/2026-05-30-stm32-nvic-priority-grouping/)

The article's `InterruptPriorities_Init()` and its runtime read-back, plus a self-test of the preemption rule. TIM2 and
USART1 are used only as two interrupt lines pended by software: the TIM2 handler pends USART1 and checks whether the
USART1 handler ran inside it (preemption) or only after it returned. Six combinations of priority group, preempt and
subpriority are run and compared with the expected result and the expected raw `NVIC->IP[]` bytes.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI, uses the HAL `cortex` module only |
| Check | LED PC13 on = all cases as expected; fast blinking = at least one differs. In the debugger: `cases[]` (`preempted`, `ip_a`, `ip_b`), `prigroup`, `aircr`, `ip_spi1` |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes. The explanation is kept here.

- The PRIGROUP table was upside down. With `n` = PRIGROUP, bits [7:n+1] of the 8-bit priority byte are the preempt
  priority and bits [n:0] the subpriority (Cortex-M4 generic user guide, AIRCR); on a 4-bit part (bits [7:4]) PRIGROUP
  0 to 3 give 4 preempt bits, 4 gives 3+1, 5 gives 2+2, 6 gives 1+3, 7 gives 0+4. The formula in the text and the HAL
  list were already right; the table and the sentences below it contradicted them.
- The HAL macros are `NVIC_PRIORITYGROUP_x`, not `NVIC_PriorityGroup_x`. Their values (7 to 3) are fixed; they do not
  change on a core with more implemented priority bits.
- PRIGROUP 7 (`NVIC_PRIORITYGROUP_0`), not 0, is the setting with no preemption. The reset value is 0, which is
  already 4 preempt bits on a 4-bit part.
- Cortex-M0/M0+ parts (F0, G0, L0) implement 2 bits and have no grouping; no STM32 H7/U5 can switch to 8 priority bits
  through `SCB->CCR`.
- `NVIC_GetPriority()` returns the priority shifted down (0x2 for a register value of 0x20); the register is
  `NVIC->IP[]`.
- Not changed, only noted: the statement that PRIGROUP "controls the nibble placement" is loose (the priority always
  sits in the upper implemented bits; PRIGROUP only splits it), and the FreeRTOS remarks about subpriority bits
  "fragmenting" PendSV/SysTick are plausible but not something this example checks.
- BOARD: the `printf()` calls of the verification snippet are replaced by variables, the examples have no console.
