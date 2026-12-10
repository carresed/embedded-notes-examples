# SPI master with DMA at register level

Article: [STM32 SPI Master Mode at Register Level: Baud Rate, CPOL/CPHA, NSS, and DMA Transfers on STM32F4](https://blog.carrese.eu/articles/2026-06-07-stm32-spi-master-register-dma/)

SPI1 as master at 5.25 MHz (84 MHz / 16, mode 0, software NSS on PA4), a polling byte transfer,
and the one-shot full-duplex DMA transfer: RX on DMA2 Stream 0, TX on DMA2 Stream 3, both
channel 3, completion interrupt on the RX stream.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 84 MHz |
| Pins | PA5 SCK · PA6 MISO · PA7 MOSI · PA4 CS (GPIO) |
| Wiring | jumper PA7 → PA6 (loopback) |
| Check | LED (PC13) on = polling byte and three 4-byte DMA transfers came back equal · debugger: `passed` = 4 |
| Status | builds in CI, not tested on hardware |

The CS functions use `BSRR` instead of the `HAL_GPIO_WritePin()` of the article, so the example
needs no HAL. The completion handler sets a flag that `main()` waits for.

## Notes on the article (corrected on 2026-12-10)

The article now has all the fixes below. The explanation is kept here; each is marked `FIX` in
`main.c`.

1. **BR[2:0] is a code, not a shift.** 000 = /2, 001 = /4, 010 = /8, 011 = /16, 100 = /32,
   101 = /64, 110 = /128, 111 = /256 (RM0368, SPI_CR1). The article's prescaler table was one
   step off everywhere (`BR_0` listed as /2), so `SPI_BAUD_10MHZ` selected /16 instead of /8, and
   `spi1_master_init()` wrote `SPI_CR1_BR_2` for "/16 = 5.25 MHz", which is /32 = 2.625 MHz.
   Correct: /16 is `BR_1 | BR_0`.
2. **DMA data size.** `DMA_SxCR_MSIZE_0 | DMA_SxCR_PSIZE_0` is 01 = 16-bit, commented as 8-bit.
   With a 16-bit memory size the DMA reads and writes two bytes per item and walks past an
   `NDTR = 4` byte buffer. 8-bit is 00 (no bit set).
3. **PA5 (SCK) left as an input.** The first MODER write cleared bits 8-11 (PA4 and PA5), the
   second set AF on PA4 (bits 8-9), PA6 and PA7, and the third turned PA4 into an output;
   PA5 (bits 10-11) was never set to AF. Now PA4 = output, PA5-PA7 = AF in one pass.
4. **OSPEEDR.** `0x3F00` covers PA4-PA6 and not PA7 (MOSI); `0xFF00` covers PA4-PA7.
5. **Stale DMA flags.** The streams must have their flags cleared before `EN` is set; the TX
   stream's transfer-complete flag was never cleared by the handler, so a second transfer may
   not start (RM0368: clear the flags before setting EN). The flags of both streams are cleared before enabling.
6. **NVIC.** `TCIE` was set but `DMA2_Stream0_IRQn` was never enabled.
7. **BSY.** The handler now waits for `BSY = 0` before releasing CS, as the article's own
   checklist says.
