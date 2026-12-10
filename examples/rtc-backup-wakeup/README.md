# RTC calendar, backup registers, tamper and wake-up timer (STM32L476)

Article: [STM32 RTC Backup Domain: VBAT, Backup Registers, Tamper Detection, and Wake-Up from Low-Power Modes](https://blog.carrese.eu/articles/2026-06-20-stm32-rtc-backup-domain-tamper-wakeup/)

Sets up the RTC from the LSE, writes the calendar once and keeps a magic value and a boot counter in the
backup registers, captures a tamper timestamp on TAMP1 (PC13), and sleeps in Stop 2 with the RTC wake-up
timer (10 s period). The code is the article's, corrected, split into functions.

| | |
|---|---|
| MCU / board | STM32L476RG, Nucleo-L476RG (LSE crystal fitted), 4 MHz MSI |
| I/O | LD2 = PA5 (toggles at each wake-up), B1 = PC13 = TAMP1 (low when pressed) |
| Check | LD2 toggles every 10 s while the MCU is in Stop 2. Debugger: `cal_time`/`cal_date` (BCD, RTC_TR/RTC_DR format, e.g. 0x00143000 / 0x00262006 after a first start), `boot_count` (increments at each reset, kept in BKP1R), `wake_count`. Press B1: `tamper_time`/`tamper_date` get the timestamp and the backup registers are erased, so the next reset re-initialises the calendar and `boot_count` restarts at 1 |
| Status | builds in CI, not tested on hardware |

DBG_STOP is set in DBGMCU so a debugger stays attached in Stop 2 (this raises the Stop current). If the
LSE does not start within about a second the program falls back to the LSI (RTCSEL = 10, prescalers 128 x 250);
the calendar is then only approximate. The Black Pill (F401) was not used: its 32.768 kHz crystal is often
not fitted, PC13 carries the LED so TAMP1 cannot be demonstrated, and the article's code uses L4/G4 register
names (see below).

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes (RM0351, RTC / RCC / PWR chapters). The code is written for the STM32L4; it
does not compile on the F4 (different names: `PWR->CR`, `RTC->TAFCR`, `EXTI->PR`, `APB1ENR`) nor on the
G4/U5 (the tamper block is a separate TAMP peripheral there).

- `RCC->BDCR |= RCC_BDCR_RTCSEL` sets both RTCSEL bits = 11 = HSE/32, not the LSE (01). The LSE was never
  started (LSEON / LSERDY).
- RTC registers are write protected after reset: the 0xCA, 0x53 keys must be written to `RTC_WPR` before
  entering init mode or writing `WUTR`.
- `RCC->APB1ENR` / `RCC_APB1ENR_PWREN` do not exist on L4 (APB1ENR1).
- TR: `0x14 << HT_Pos` should be 1 (hours tens, 2 bits). DR: year tens must be 2 for 2026 (the year register
  holds 00-99), the weekday 0 is invalid (1 = Monday ... 7 = Sunday; 2026-06-20 is a Saturday = 6).
- `RTC_TAMPCR_TSIE` does not exist (the timestamp interrupt is `RTC_CR_TSIE`); to timestamp a tamper event
  `TAMPTS` is needed. There is no `RTC_IRQHandler` on L4: tamper and timestamp use `TAMP_STAMP_IRQHandler`
  through EXTI line 19; the wake-up timer uses `RTC_WKUP_IRQHandler` through EXTI line 20. Both lines need
  IMR1 + RTSR1 and the NVIC enable, and the EXTI pending bit must be cleared (`EXTI_PR1_PIF20`, not `PR20`).
  The checklist said SYSCFG; the EXTI lines of RTC events are not routed through SYSCFG.
- Wake-up timer: WUCKSEL = 3 is RTCCLK/2, CK_SPRE (1 Hz) is 10x, so 4; `WUTR = 9999` gave about 2.8 hours
  for a "10 s" interval (WUTR = 9). `WUTR` is written with WUTE = 0 and WUTWF = 1; init mode is not needed
  (and stops the calendar).
- `PWR_CR1_LPDS` / `PDDS` do not exist on L4; the low-power mode is selected with `LPMS` (010 = Stop 2). With
  PDDS the F4 code would have entered Standby, not Stop.

## Notes on the article (not changed)

- The F4 backup registers are `RTC_BKPxR` inside the RTC (20 of them), not a separate BKP peripheral
  (that is the F1). The L4 has 32.
- RTC alarms can wake the MCU from Standby (also on F4); the statements saying only the wake-up timer can do
  it are, as far as I know, not right (RM0090 / RM0351, low-power modes). I did not change them.
- The client story says WUTR can be written with WUTE = 1; the reference manual requires WUTE = 0 and WUTWF = 1
  (as in the corrected code).
- With the tamper filter on (`TAMPFLT` != 0) the per-pin interrupt enable `TAMP1IE` is needed; the example sets
  it besides `TAMPIE`. I could not verify on hardware which of the two the article's configuration needs.
- The example loops "store sample, program wake-up, sleep"; Standby mode (backup registers surviving a wake-up
  reset) is not exercised.
