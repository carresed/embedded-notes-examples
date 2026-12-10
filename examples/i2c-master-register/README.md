# I2C master at register level: timing, write/read, LM75

Article: [STM32 I2C Master Mode at Register Level: SCL Timing, Start/Stop, and Multi-Byte Transfers](https://blog.carrese.eu/articles/2026-06-03-stm32-i2c-master-register-level/)

I2C1 in standard mode (100 kHz) with the article's CCR/TRISE values, the master write and read
sequences, and the LM75 temperature read. The article does not show the initialisation or the
pins, so `i2c_init()` adds them (open-drain AF4 on PB6/PB7, `CR2.FREQ` = 42, timing registers
written while `PE = 0`).

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 84 MHz, PCLK1 = 42 MHz |
| Wiring | LM75 (0x48): SCL → PB6, SDA → PB7, 3.3 V, GND; pull-ups on the bus (internal ones are enabled as a convenience) |
| Check | debugger: `temperature_c` · LED (PC13) on = sensor answered, fast blink = no ACK |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

1. **TRISE in standard mode.** The article wrote `I2C1->TRISE = 42`. The register holds the
   maximum rise time in PCLK1 cycles **plus one** (RM0368, I2C_TRISE), so 1000 ns at 42 MHz is
   43. The article now says 43; marked `FIX` in `main.c`. (The fast-mode value, 13, was right.)
2. **No timeouts in the transfer functions.** `i2c_master_write()` and `i2c_master_read()` are
   the article's code and wait forever if the slave does not answer. `main()` therefore probes
   the address first with the article's `wait_flag()` (it also needs `micros()`, taken from the
   DWT cycle counter here).
3. **Receive of 1 or 2 bytes.** The reference manual describes special sequences for N = 1 and
   N = 2 (ACK cleared before ADDR is cleared, `POS` for N = 2). The article's loop clears ACK
   after ADDR, which leaves a few CPU cycles of margin before the last byte's ninth clock; an
   interrupt in that window would make it fail. I kept the article's code and did not test the
   two-byte case on hardware.
