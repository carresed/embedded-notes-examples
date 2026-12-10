# SPI master, full duplex, at register level

Article: [STM32 SPI Master Full-Duplex — Register-Level Configuration on STM32F4](https://blog.carrese.eu/articles/2026-07-02-stm32-spi-register-master-full-duplex/)

SPI1 as master at 5.25 MHz (84 MHz / 16, mode 0, software NSS): the four configuration steps,
the blocking `spi_write_read()`, the interrupt-driven exchange and the MAX31865 register read.
`main()` runs a loopback test, so no sensor is needed.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 84 MHz |
| Pins | PA5 SCK · PA6 MISO · PA7 MOSI · PA4 CS (GPIO) |
| Wiring | jumper PA7 → PA6 (loopback) |
| Check | LED (PC13) on = blocking transfer and two interrupt-driven transfers returned the pattern · debugger: `loopback_ok` = 3 |
| Status | builds in CI, not tested on hardware |

With a MAX31865 board instead of the jumper (CS on PA4), `max31865_config` shows its
configuration register.

## Notes on the article (corrected on 2026-12-10)

The article now has all the fixes below. The explanation is kept here; each is marked `FIX` in
`main.c`.

1. **Macro names that do not exist.** `GPIO_MODER_MODER5_AF`, `GPIO_MODER_MODER7_AF`,
   `GPIO_MODER_MODER6_AF`, `GPIO_PUPDR_PUPDR5_Msk`, `GPIO_PUPDR_PUPDR7_Msk`,
   `GPIO_PUPDR_PUPDR6_Msk` and `GPIO_PUPDR_PUPDR6_PullUp` are not in the STM32F4 CMSIS header
   (the code does not compile). Alternate function is `MODERx_1` (binary 10); the pull fields
   are `GPIO_PUPDR_PUPDx_Msk`, and pull-up is `GPIO_PUPDR_PUPD6_0`.
2. **SPI1 clock.** Step 1 enables GPIOA but never `RCC_APB2ENR_SPI1EN`. Without it the SPI1
   registers ignore writes.
3. **RXNEIE on the second transfer.** `spi_start_transfer()` relies on `RXNEIE` set once in
   `CR2`, but the completion path clears `RXNEIE | TXEIE`. The first transfer works, the second
   never receives a byte and `spi_busy` never clears. It is now set at the start of every
   transfer.
4. **MAX31865 read.** The function returned `rx[0] << 8 | rx[1]`. `rx[0]` is shifted in while the
   address byte goes out and has no meaning; the register value is `rx[1]`. (A 16-bit register,
   such as the RTD value, needs a 3-byte transfer.)

The prose says a 16-bit write to `DR` with `DFF = 0` sends two frames. I did not verify that on
hardware; the example uses byte accesses like the article, which are correct either way.
