# STM32H7: D-Cache coherency with DMA

Article: [STM32H7 D-Cache Coherency: The DMA Pitfall Every Embedded Engineer Must Understand](https://blog.carrese.eu/articles/2026-06-14-stm32h7-dcache-dma-coherency/)

I-cache and D-cache are on, and DMA1 Stream 0 does memory-to-memory copies between 32-byte
aligned buffers in AXI SRAM, so no peripheral or wiring is needed. The program shows the two
failure modes and their fixes from the article, then the non-cacheable MPU region:

1. TX path: the CPU fills `dma_tx`; the copy without `SCB_CleanDCache_by_Addr()` moves the old SRAM
   content, with the clean it moves the new data.
2. RX path: the CPU has the destination cached; after the DMA, a read without
   `SCB_InvalidateDCache_by_Addr()` returns the stale lines, with the invalidate the fresh data.
3. A 16 KB MPU region at 0x24004000 (TEX = 001, C = B = S = 0) holds `.noncacheable` (see
   `h743-dcache.ld`): no maintenance is needed there.

| | |
|---|---|
| MCU / board | STM32H743 (Nucleo-H743ZI), 64 MHz HSI, caches on |
| Check | LD1 green (PB0) = all correctly handled cases are right; LD3 red (PB14) = failure. Debugger: `stale_tx` and `stale_rx` should be 1 (the missing maintenance shows), `checks_failed` 0 |
| Status | builds in CI, not tested on hardware |

The article's `HAL_MPU_ConfigRegion()` call is replaced by direct MPU register writes (the
repository has no HAL for the H7). The SPI/HAL parts of the article are not reproduced; the
cache calls are the same.

## Notes on the article (corrected on 2026-12-10)

The article now has the fixes below (Cortex-M7 / ARMv7-M MPU memory attributes, RM0433).

1. **Reserved MPU attribute combination.** The MPU example used `TEX_LEVEL1`, not cacheable and
   *bufferable* (TEX = 001, C = 0, B = 1). In ARMv7-M that combination is reserved; normal
   non-cacheable memory is TEX = 001, C = 0, B = 0. Now `MPU_ACCESS_NOT_BUFFERABLE`. The prose "strong
   ordering" for the pool was also wrong: strongly-ordered is TEX = C = B = 0.
2. **DTCM.** The checklist said DMA access to DTCM is "slower": DMA1/DMA2 cannot reach DTCM at
   all (only the CPU and MDMA can), and DTCM is never cached.

Not changed in the article: for an RX buffer the CPU has written or read before, it is safer to
clean-and-invalidate it before the DMA starts (this example does), otherwise a dirty line can be
evicted over the DMA data. The "15-20 % performance hit" figure was not checked.
