# PVD interrupt on EXTI line 16 (STM32G474)

Article: [STM32 PVD (Programmable Voltage Detector): Replacing External Supervisor ICs with On-Chip Brownout Detection](https://blog.carrese.eu/articles/2026-06-27-stm32-pvd-programmable-voltage-detector/)

The article's step-by-step PVD set-up (threshold LEV6, EXTI line 16 on both edges, NVIC) and the
ISR that reads `PWR_SR2.PVDO` to tell a brown-out from the recovery. The undefined emergency
functions are replaced by counters and the LED. The event-mode, "direct reset" and backup-SRAM
parts of the article are not part of the example.

| | |
|---|---|
| MCU / board | STM32G474 (NUCLEO-G474RE), 16 MHz HSI, VDD 3.3 V |
| Check | Debugger: `brownout_count`, `restored_count`, `PWR->SR2` bit 11 (PVDO). LD2 (PA5) on while VDD is below the threshold. After start `restored_count` = 1: `main()` raises line 16 by software once, so the ISR runs with PVDO = 0 |
| Real test | Needs VDD lowered below about 2.8 V (adjustable supply feeding the board's 3V3 rail; check the Nucleo manual for the supply jumpers). At 3.3 V the detector cannot trigger, and on the G4 there is no way to raise the threshold above LEV6 (see note 1). Not done here |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

1. **LEV7 is not 3.05 V.** On the G4 (RM0440, PWR_CR2) PLS = 111 selects the external input
   PVD_IN (PB7, compared with VREFINT). The internal levels are 000..110, nominally 2.0, 2.2, 2.4,
   2.5, 2.6, 2.8 and 2.9 V (these are the figures in ST's HAL, `PWR_PVDLEVEL_0..6`; the
   datasheet gives rising and falling values about 100 mV apart). The article's LEV0..LEV3 rows
   were also off. The examples now use LEV6, the highest internal level; the table has the fix.
   Note: `PWR_CR2_PLS_LEV7` in the CMSIS header is 0xE (111), so selecting it with PB7 floating
   gives an undefined PVDO.
2. **Edge polarity.** PVDO is 1 when VDD is below the threshold, so the EXTI rising edge is the
   brown-out and the falling edge is the recovery. The article's comments said the opposite, and
   the event-mode example enabled only the falling edge (it would wake on recovery, not on the drop).
3. **Event mode / Stop.** Waking by an EXTI event needs `__WFE()`, not `__WFI()`, and Stop
   needs `SCB->SCR.SLEEPDEEP`. After wake-up from Stop execution continues after the WFE; it is not
   a reset, so "check PVDO in main()" does not apply.

## Notes on the article (not changed)

- The "direct reset mode" (`PWR_CR1_PVDR`) is not present in the CMSIS header of the STM32U5
  (which has no PWR_CR2.PLS either: the PVD is in `PWR_SVMCR`, with the PWR clock in AHB3).
  I could not check H5 and G0; treat that section as unverified.
- "Backup SRAM (4 KB on G4)": the G4 has no backup SRAM (it has the TAMP backup registers); the
  motor-controller example needs a part that has one (e.g. F4, H7, U5).
- `EXTI->PR1 |= ...` reads the register and writes it back, which clears the pending bit of every
  EXTI line that is pending at that moment; `EXTI->PR1 = EXTI_PR1_PIF16;` clears only line 16.
  Kept as in the article (only line 16 is used here).
- The PVD is not available in Standby on STM32 parts, so the "wake from Stop or Standby" claim
  holds for Stop only.
