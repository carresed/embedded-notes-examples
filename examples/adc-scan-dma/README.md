# ADC scan with circular DMA

Article: [STM32 ADC Scan Sequence with DMA: Continuous Multi-Channel Acquisition on STM32F4](https://blog.carrese.eu/articles/2026-06-06-stm32-adc-scan-dma-continuous-conversion/)

Four channels (PA0–PA3 = ADC1_IN0–IN3) converted continuously with a 15-cycle sampling time at
21 MHz ADC clock, DMA2 Stream 0 writing into a 256-sample circular buffer, and the article's
per-frame processing (average per channel, min/max of channel 0, battery voltage).

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 84 MHz, ADC clock 21 MHz |
| Inputs | PA0..PA3, 0–3.3 V (e.g. PA0 to 3V3, PA1 to GND) |
| Check | debugger: `frame.avg[]` (raw 0..4095), `sample_count` +256 per frame (~330 µs: 27 cycles × 256 / 21 MHz) · LED toggles once per second |
| Status | builds in CI, not tested on hardware |

`process_adc_frame()` is the article's function plus a few lines that store its results in the
global `frame` (the original only keeps locals). It reads `adc_buf` while the DMA keeps writing
it: at ~330 µs per frame the loop has to finish before the DMA wraps; a half-transfer interrupt
with a double buffer, as the article's checklist suggests, removes that constraint.

## Notes on the article (corrected on 2026-12-10)

The article now has all the fixes below. The explanation is kept here.

1. **No calibration on the F4.** `adc_calibrate()` used `ADC_CR2_CAL`, which does not exist in
   the STM32F4 headers: the F4 ADC has no self-calibration (F1, F3, L4, G4 do). What is needed
   after `ADON` is the stabilisation time t_STAB (about 3 µs). The function is now `adc_power_on()`.
2. **ADCPRE.** The field is a code: 00 = /2, 01 = /4, 10 = /6, 11 = /8. `(2 << ADCPRE_Pos)`
   was /6 = 14 MHz, not the 21 MHz in the comment. Now 1.
3. **DDS.** With `DDS = 0` the ADC stops issuing DMA requests after the last transfer
   programmed in the DMA controller; for a circular buffer it must be 1.
4. **ADON overwritten.** `ADC1->CR2 = CONT | DMA` cleared the `ADON` set earlier, and `SWSTART`
   followed `ADON` immediately. `CR2` is now written once with `ADON` set, after the delay.
5. **DMA channel.** `DMA_SxCR_CHSEL_0` is channel 1; ADC1 is channel 0 of DMA2 Stream 0
   (RM0368, DMA2 request mapping), so the field stays 0.
6. **FCR.** `DMA_SxCR_DMDIS` does not exist (the bit is `DMA_SxFCR_DMDIS`), and setting it
   *disables* direct mode, the opposite of the comment. Direct mode (no FIFO) is `FCR = 0`.
7. **Handler.** `DMA2_Stream0->SR` does not exist: the stream flags are in `DMA2->LISR` /
   `LIFCR`. `DMA2_Stream0_IRQn` was also never enabled in the NVIC.
8. **PUPDR mask.** `&= ~(a) | (b) | ...` only negates the first term. Now `&= ~((a) | (b) | ...)`.
9. **Numbers.** 21 MHz / (15 + 12) cycles is 777 kSPS in total (194 kSPS per channel), not
   1.8 MSPS; 256 samples are 64 scans, not 256, and fill in ~330 µs.
