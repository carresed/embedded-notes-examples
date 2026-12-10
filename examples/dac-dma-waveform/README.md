# DAC + TIM6 trigger + circular DMA: sine wave generator

Article: [STM32 DAC with Timer Trigger + DMA: Generating Arbitrary Waveforms Without CPU Overhead](https://blog.carrese.eu/articles/2026-06-19-stm32-dac-timer-trigger-dma-waveform/)

DAC channel 1 (PA4) updated at 48 kS/s by TIM6 TRGO; DMA1 Stream 5 channel 7 copies a 256-point
left-aligned sine table in circular mode, giving a 187.5 Hz sine over 0..3.3 V with no CPU load.
Defining `DAC_DUAL` in the CMake file builds the article's dual-channel variant instead
(PA4 sine + PA5 cosine, one 32-bit DMA transfer per trigger to `DHR12LD`).

| | |
|---|---|
| MCU / board | STM32F407 on STM32F4-Discovery, 168 MHz from the 8 MHz HSE (`common/f4discovery.h`); TIM6 clock 84 MHz |
| Pins | PA4 = DAC_OUT1 (PA5 = DAC_OUT2 in dual mode), analogue mode |
| Check | scope on PA4: 187.5 Hz sine, 0..3.3 V · debugger: `self_test_ok` = 1 (min/max of `DAC->DOR1` over 12 ms), green LED (PD12) on, red (PD14) = failure, see `fail_mask` |
| Status | builds in CI, not tested on hardware |

The DAC is not on the F401/F411 of the Black Pill boards, hence the F407 Discovery.

## Notes on the article (corrected on 2026-12-10)

The article now has the fixes below. The explanation is kept here (RM0090, DAC and DMA chapters).

1. **TSEL1.** `DAC_CR_TSEL1_0` is TSEL1 = 001, which on the F407 is TIM8 TRGO (000 = TIM6, 010 = TIM7,
   011 = TIM5, 100 = TIM2, 101 = TIM4, 110 = EXTI line 9, 111 = software). TIM6 is 000: nothing to set.
   With the original line the DAC would never be triggered by TIM6.
2. **Alignment.** The table is left-aligned (`<< 4`) but was sent to `DAC_DHR12R1`, which is
   right-aligned: only bits 11:0 are used, so the output would be (value x 16) mod 4096, a distorted waveform. The target is `DHR12L1`.
3. **FCR.** `DMA_FCR_DMDIS` does not exist (the bit is `DMA_SxFCR_DMDIS`) and DMDIS = 1 *disables*
   direct mode, the opposite of the comment. Direct mode is `FCR = 0`.
4. **DMA request timing.** The DAC raises the DMA request when the trigger occurs (with DMAENx set),
   not after the conversion completes.
5. **Wake-up time.** The F407 datasheet gives t_WAKEUP = 6.5 us typical, 10 us maximum; the article's
   "1 us = 10 NOPs at 168 MHz" was wrong in both numbers (10 NOPs are about 60 ns).
6. **Dual channel.** In dual mode a single DMA request (DMAEN1, Stream 5) serves both channels; no
   second stream is used. The DMA moves one 32-bit word to `DHR12LD` (ch1 in bits 15:4, ch2 in bits
   31:20, which is what the little-endian `dual_dac_t` gives), so MSIZE = PSIZE = word; the buffer
   must be 4-byte aligned (a packed struct is not). `TSEL2`/`TEN2` must match channel 1.

Observations not changed in the article: the timer is started in Step 2, before the DAC and the DMA
are configured (harmless, the first triggers are ignored, but the text says to wait before starting
the timer); the table is filled after the DMA is enabled (the example fills it first); "84 MHz APB1"
should be the 84 MHz APB1 *timer* clock (APB1 itself is 42 MHz); the DAC settling time (3 us typical)
does not depend on the APB1 clock.
