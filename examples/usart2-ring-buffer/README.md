# UART ring buffers with interrupts: RXNE in, TC-driven out, command parser

Article: [STM32 USART Interrupt-Driven Ring Buffer: Lock-Free RX/TX on STM32F4](https://blog.carrese.eu/articles/2026-06-04-stm32-usart-interrupt-ring-buffer/)

USART2 at 115200 baud with lock-free single-producer/single-consumer ring buffers: RXNE fills
the RX buffer, the TC interrupt drains the TX buffer and switches itself off when it is empty.
A small line parser answers commands.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill) at 84 MHz, APB1 = 42 MHz |
| Wiring | USB-serial adapter: RX → PA2, TX → PA3, GND |
| Try | 115200 8N1: `help`, `led` (toggles PC13), `hello Davide` |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The BRR comment is fixed in the article. The explanation is kept here.

- The LED is PC13 on the Black Pill; the article toggles PA5 (Nucleo LED).
- The BRR comment said `42000000 / 115200 = 365 -> 0x16D`; integer division gives **364
  (0x16C)**. The baud rate is still within 0.2 %, so the code works.
