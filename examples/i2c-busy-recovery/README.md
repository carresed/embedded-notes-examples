# I2C BUSY flag stuck high: bus recovery with 9 clocks and SWRST

Article: [STM32F1/F4 I2C BUSY Flag Stuck High: Errata Workaround, SWRST and 9-Clock Bus Recovery](https://blog.carrese.eu/articles/2026-12-10-stm32-i2c-busy-flag-stuck-bus-recovery/)

After a reset in the middle of a transfer, or a glitch on SCL/SDA, a slave can keep SDA low and
the STM32F1/F4 I2C peripheral can keep `BUSY` set: every transfer then ends in `HAL_BUSY`.
`i2c1_bus_recover()` from the article clocks SCL as GPIO until the slave lets SDA go (at most 9
clocks), forces a STOP-like edge and pulses `SWRST`. `i2c_write_retry()` runs it again when a
transfer fails with `HAL_BUSY` or `HAL_TIMEOUT`.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI, STM32F4 HAL |
| Wiring | I2C1: PB6 = SCL, PB7 = SDA, any slave with pull-ups; set `I2C_SLAVE_ADDR` in `main.c` (default 0x3C) |
| LED (PC13), once per second | 1 blink = ACK · 2 blinks = NACK (bus OK, nobody at that address) · 3 blinks = still BUSY/TIMEOUT · steady 2 s at start-up = a line is still held low |
| Try it | hold SDA to GND with a wire, reset, release: the next write goes through |
| Status | builds in CI, not tested on hardware |

This example uses ST's STM32F4 HAL like the article does; `main()` adds the I2C pin setup
(`HAL_I2C_MspInit`), the SysTick handler and the LED.
