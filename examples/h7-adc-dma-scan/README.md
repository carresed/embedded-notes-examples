# STM32H7: ADC scan with circular DMA

Article: [STM32 ADC + DMA Scan Mode: Continuous Conversion on H723, H743 and U5](https://blog.carrese.eu/articles/2026-06-08-stm32-adc-dma-scan/)

ADC1 converts channels 5, 6, 7, 8 in a continuous scan; DMA1 Stream 0 (request 9 through DMAMUX1)
writes the 16-bit results into a 256-sample circular buffer placed in D2 SRAM (section `.sram` in
`h743-adc.ld`; DTCM is not reachable by DMA1/DMA2). The ADC kernel clock is HSI/8 = 8 MHz, so a
sample takes about 5 us (32.5 + 8.5 cycles at 16-bit resolution).

| | |
|---|---|
| MCU / board | STM32H743 (Nucleo-H743ZI), 64 MHz HSI, caches off |
| Inputs | PB1 (ch 5), PF12 (ch 6), PA7 (ch 7), PC5 (ch 8), 0 to 3.3 V (e.g. PB1 to 3V3, PF12 to GND) |
| Check | LD1 green (PB0) = 100 buffer wraps, no DMA error, no ADC overrun; LD3 red (PB14) = failure. Debugger: `adc_buffer[]`, `latest[4]`, `tc_count` |
| Status | builds in CI, not tested on hardware |

The article's example is written for the H7 (H723/H743), so this example targets the Nucleo-H743ZI
and not the STM32U5 mentioned in its comparison table; that section has no code. On the U5 the
equivalent is ADC1/ADC4 with GPDMA (linked-list nodes, `GPDMA1_Channel0`), calibration after
`ADVREGEN`, and a different request routing: not covered here.

## Notes on the article (corrected on 2026-12-10)

The article now has the fixes below (RM0433: ADC chapter, DMAMUX, DMA, RCC). The explanation is kept here.

1. **ADC kernel clock.** After reset `D3CCIPR.ADCSEL` selects `pll2_p_ck`, which is off, so the
   ADC has no clock and calibration never completes. The example selects `per_ck` (HSI) with
   `ADC12_COMMON->CCR.PRESC` = /8.
2. **Deep power-down.** `ADC1->CR` resets to `DEEPPWD = 1`; `ADVREGEN` cannot be set until it is
   cleared. The article only set `ADVREGEN`.
3. **DMA control.** `ADC_CFGR_DMAEN` and `ADC_CFGR_DMACFG` do not exist on the H7 (they are G4/L4
   names). Data management is `CFGR.DMNGT`: 01 = DMA one shot, 11 = DMA circular.
4. **Sampling time.** `ADC_SMPR1_SMP0_2` is the field of channel 0, not 5, and 100b is 32.5
   cycles (not 92.5). All four channels got the reset default of 1.5 cycles. Now `SMP5_2`..`SMP8_2`.
5. **PCSEL.** On the H7 a channel must also be enabled in `ADCx->PCSEL`, otherwise its
   conversion result is not valid. Missing in the article.
6. **DMAMUX.** The H7 has no `DMA_SxCR_CHSEL`; the request is routed by DMAMUX1. For DMA1 Stream 0
   (DMAMUX1 channel 0) `DMAMUX1_Channel0->CCR = 9` selects `adc1_dma`.
7. **Direction.** `DMA_SxCR_DIR_0` is memory-to-peripheral; peripheral-to-memory is `DIR = 00`.
8. **Clocks.** `DMA1EN` and the D2 SRAM clocks (`D2SRAM1EN`..`D2SRAM3EN` in `AHB2ENR`) are off
   after reset; the article places the buffer in SRAM1 but never enables it.

Not changed in the article: the U5 table (for example "DMA transfer by burst (DFSDM-like)" and the
alignment row) is hard to match to RM0456 and was not verified; with the D-Cache enabled the
buffer would also need the cache handling described in the dcache article.
