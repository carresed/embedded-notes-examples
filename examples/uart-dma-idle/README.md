# UART reception of variable-length data with DMA + IDLE line

Article: [STM32 UART Reception with DMA and IDLE Line Detection: Variable-Length Data Without Losing Bytes](https://blog.carrese.eu/articles/2026-12-01-stm32-uart-dma-idle-line-variable-length/)

USART2 RX goes to a circular DMA buffer (DMA1 Stream 5, channel 4). New bytes are processed on
three events: DMA half transfer, DMA transfer complete and UART IDLE line, so a message of any
length is handled as soon as the line goes quiet. The demo echoes everything back.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI |
| Wiring | USB-serial adapter: RX → PA2, TX → PA3, GND → GND |
| Use | terminal at 115200 8N1: whatever you type or paste comes back |
| Status | builds in CI, not tested on hardware |

The DMA/IDLE code is the one from the article; GPIO, baud rate and the echo FIFO are added to make
it a complete program.
