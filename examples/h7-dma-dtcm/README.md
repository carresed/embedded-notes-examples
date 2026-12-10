# STM32H7: DMA1/DMA2 cannot reach DTCM

Article: [STM32H7 DMA Buffers in DTCM: Why Transfers Fail and How to Fix the Linker Script](https://blog.carrese.eu/articles/2026-12-02-stm32h7-dma-dtcm-buffers-linker-script/)

The linker script `h743-dma.ld` puts `.data` and `.bss` in DTCM, like the default CubeIDE script,
and adds the `.dma_buffer` section in D2 SRAM from the article. The demo runs two
memory-to-memory copies on DMA1 Stream 0:

1. source in `.bss` (DTCM): transfer error, the destination stays empty;
2. source marked `DMA_BUFFER` (D2 SRAM): the copy works.

`dma12_can_reach()` from the article predicts both results.

| | |
|---|---|
| MCU / board | STM32H743 (Nucleo-H743ZI), 64 MHz HSI, caches off |
| LEDs | LD1 green (PB0) = both results as expected; LD3 red (PB14) = something unexpected |
| Debugger | `result_dtcm` = `DMA_ERROR`, `result_d2` = `DMA_OK` |
| Status | builds in CI, not tested on hardware |
