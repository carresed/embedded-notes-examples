# USART at register level: BRR, interrupt ring buffers, line parsing

Article: [STM32 USART Interrupt-Driven Communication — Register-Level Configuration on STM32F4](https://blog.carrese.eu/articles/2026-07-04-stm32-usart-interrupt-register-level/)

USART1 at 115200 baud (BRR = 0x2D9 at 84 MHz, as computed in the article), TXE-driven
transmission from a ring buffer, RXNE reception into a ring buffer, and the article's line
assembler `process_nmea()`. Each complete line comes back with its sentence type and length.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill) at 84 MHz (25 MHz HSE) |
| Wiring | USB-serial adapter: RX → PA9, TX → PA10, GND |
| Try | 115200 8N1, send `$GPGGA,123519,4807.038,N,...` + Enter → `got GPGGA (n chars)` |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

Point 1 is fixed in the article. The explanation is kept here.

1. **`'\n'` and `'\r'` were broken in the published code.** In `process_nmea()` the two
   character constants appeared as a quote, a line break and a quote, so the snippet does not
   compile as shown. The intended code is `byte == '\n'` and `byte != '\r'`.
2. **GPS example.** The practical example configures the GPS on USART2 (9600 baud) but parses the
   USART1 receive buffer, and no USART2 interrupt handler is shown. This example keeps a single
   port (USART1) for both directions.
3. **NVIC.** `usart1_init()` does not enable `USART1_IRQn`; `main()` does.
