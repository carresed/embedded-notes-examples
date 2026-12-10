# ADC + DMA circular mode, processed half by half (HT/TC callbacks)

Article: [STM32 DMA Circular Mode with Double Buffering: The Pattern That Prevents Data Loss](https://blog.carrese.eu/articles/2026-05-29-stm32-dma-circular-double-buffer/)

The article's HAL pattern: ADC1 converts continuously into a 128-sample buffer through DMA2 Stream 0 in circular mode; the
half-transfer callback copies the first half, the transfer-complete callback the second, while the DMA fills the other one.
The ADC/DMA initialisation (CubeMX in the article) is written out in `HAL_ADC_MspInit()` and `main()`.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 84 MHz from the 25 MHz HSE, ADC clock 21 MHz; uses the HAL `adc`, `dma`, `cortex`, `rcc` modules |
| Signal | internal VREFINT (channel 17), 480-cycle sampling: 42.7 kS/s, one 64-sample half every 1.5 ms. Nothing to wire (the article's PA0 would float) |
| Check | LED PC13 on after 400 callbacks = HT/TC strictly alternating, every sample in the VREFINT range, and the DMA `NDTR` shows it is writing the other half (HT: NDTR <= 64, TC: NDTR > 64). Fast blinking = failure, see `fail_mask`; `ht_count`, `tc_count`, `adc_frame[]` |
| Status | builds in CI, not tested on hardware |

Memory-to-memory transfers cannot use circular mode (RM0368, DMA_SxCR: circular mode is not available in memory-to-memory
mode), hence an ADC source. The article does not use double-buffer mode (`DBM`, `M0AR`/`M1AR`, `CT`), so the example does not either:
it is the circular HT/TC scheme only.

## Notes on the article (corrected on 2026-12-10)

The article now has the fix. The first listing used `memcpy()` without `<string.h>` and `hadc1` without a declaration; the include and
an `extern ADC_HandleTypeDef hadc1;` were added.

Observations not changed in the article:

- The HAL needs `ContinuousConvMode = ENABLE` and `DMAContinuousRequests = ENABLE` (the `DDS` bit) for the ADC to keep issuing DMA
  requests after the first pass; the article leaves this to CubeMX and does not say so.
- Each callback copies into the single `adc_frame[]`. If `adc_process_loop()` is still working on it when the next half completes
  (1.5 ms here), the frame is overwritten while being read: the copy moves the race from `adc_buf` to `adc_frame`. Process the half
  in place, or use two frames, when the processing can be slower than one half period.
- The data-logger section: 4 channels x 50 kHz x 2 bytes = 400 kB/s, but 921600 baud is about 92 kB/s (10 bits per byte), so the
  UART cannot export "one second of data" at the rate it is acquired; one second is also 400 kB, more than the RAM of most F4 parts.
- The remark about older F0 sub-families needing a software timer instead of the half-transfer interrupt could not be matched with
  the F0 reference manual; the DMA of the F0/F1/L0/L1 does have a half-transfer flag.
- `SCB_InvalidateDCache_by_Addr()` in CMSIS 5.9 does compensate for an unaligned start (it adds the offset to the size), but invalidating a
  line shared with other data still discards their pending writes, so aligning the buffer to 32 bytes remains the right advice.
