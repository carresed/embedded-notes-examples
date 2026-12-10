# I2C v2 master at register level: TIMINGR, sequences and error flags (STM32G474)

Article: [STM32 I2C Master Mode: Register-Level Configuration and Error Handling](https://blog.carrese.eu/articles/2026-06-25-stm32-i2c-master-register-error-handling/)

I2C1 as master at 400 kHz (170 MHz kernel clock, `TIMINGR = 0x30C5293F`) with the article's
`I2C_Master_Transmit()` and `I2C_Master_Read_Register()`. `main()` addresses 0x4C on a bus with no
slave, so the address byte is NACKed and both functions take their NACKF path. The clock set-up
(HSI16 + PLL to 170 MHz) and GPIO are glue. The article's bus-recovery and peripheral-reset
functions are not included (they call ST HAL functions) and neither is the STTS751 sensor code.

| | |
|---|---|
| MCU / board | STM32G474 (NUCLEO-G474RE), 170 MHz |
| Wiring | none needed: PB6 (SCL) and PB7 (SDA) unconnected. Optional 4.7 kOhm pull-ups to 3.3 V (internal ones are enabled but weak) |
| Check | LD2 (PA5) on = NACK seen twice (missing address); fast blink = a device answered 0x4C. Debugger: `nack_count` (expected 2), `last_result` |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

1. **TIMINGR field layout.** In I2C_TIMINGR (RM0440) SCLL is bits 7:0, SCLH 15:8,
   SDADEL 19:16, SCLDEL 23:20, PRESC 31:28. The article put SCLL and SCLH the wrong way round
   and shifted SDADEL by 12 and SCLDEL by 16, so the fields overlapped. SDADEL and SCLDEL are
   4-bit fields (max 15): 50 does not fit with PRESC = 0. The article now uses PRESC = 3
   (t_PRESC = 23.5 ns): SCLL = 63, SCLH = 41 (about 2.5 us period), SCLDEL = 12, SDADEL = 5,
   `TIMINGR = 0x30C5293F`. Also, tSDADEL = SDADEL x tPRESC (no "-1"; only SCLDEL, SCLL and
   SCLH have the +1), and the article's "170 ns period" for 170 MHz is 5.88 ns.
2. **`I2C_CR2_NOSTRETCH` does not exist.** NOSTRETCH is bit 17 of `I2C_CR1`, it only applies to
   slave mode and must stay cleared in master mode (CR2 bit 17 is part of NBYTES). It was removed
   from the combined transfer, together with the note about it.
3. **Timeout enable bit.** Timeout A is enabled with `I2C_TIMEOUTR_TIMOUTEN` (bit 15);
   `TEXTEN` (bit 31) is the extended clock timeout B. With TIDLE = 0 the timeout is
   (TIMEOUTA + 1) x 2048 x t_I2CCLK, which for 0x0FFF at 170 MHz is about 49 ms, not 3 ms.
   TIMEOUTA may only be written while TIMOUTEN = 0 (it is, after reset).

## Notes on the article (not changed)

- Both functions return `void`, so the caller cannot tell a NACK from success and
  `STTS751_Read_Temp()` would use an uninitialised `data[]` on error. The example adds a counter
  (marked `EXAMPLE`) to make the NACK visible.
- After a NACK the peripheral sends a STOP by itself in master mode (RM0440, I2C master
  communication), so STOPF is set; the article's NACK path clears only NACKF. `main()` clears
  STOPF afterwards.
- OVR can only occur in slave mode with NOSTRETCH = 1. In master mode SCL is stretched until
  software serves TXIS/RXNE, so the article's "ISR latency too high" cause for OVR does not apply.
- `__HAL_I2C_SOFT_RESET()` is not a macro I know in ST's HAL; the register-level equivalent is
  clearing `PE` and keeping it low for at least 3 APB clock cycles before setting it again.
- The STTS751 register map (temperature high byte 0x00, low byte 0x02) should be checked before
  relying on a two-byte read from 0x00.
