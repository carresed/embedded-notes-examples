# TIM1 centre-aligned PWM with dead time, complementary output and break

Article: [STM32 Advanced Timer PWM: Dead-Time Insertion and Complementary Outputs at Register Level](https://blog.carrese.eu/articles/2026-06-10-stm32-advanced-timer-pwm-deadtime-complementary/)

TIM1 CH1 (PA8) and CH1N (PA7) at 20 kHz, centre-aligned, 50 % duty, 300 ns dead time (DTG = 50),
break input on PB12 (active high, filtered), `compute_dtg()` and the break handler. **No power stage
is assumed**: the outputs only toggle pins, connect a scope or a logic analyser.

| | |
|---|---|
| MCU / board | STM32F407 on STM32F4-Discovery, 168 MHz from the 8 MHz HSE (`common/f4discovery.h`); TIM1 clock = 168 MHz |
| Pins | PA8 = CH1, PA7 = CH1N (AF1), PB12 = BKIN (AF1, pull-down enabled) |
| Check | scope on PA8/PA7: 20 kHz, both low for ~298 ns around each edge · debugger: `self_test_ok` = 1, green LED (PD12) on; red (PD14) = failure, see `fail_mask` |
| Status | builds in CI, not tested on hardware |

The article's code needs 168 MHz (ARR = 4199, DTG = 50), which the F401 cannot reach (TIM1 would
run at 84 MHz: ARR = 2099, DTG = 25), hence the F407 Discovery. The self test issues a software
break (`EGR.BG`) and checks that the break interrupt fires and that `AOE` restores `MOE`; it also
checks `compute_dtg()` against a decoder of the DTG field for requests in all four ranges and for
CKD = 0 and 1. Break from the pin: drive PB12 high.

## Notes on the article (corrected on 2026-12-10)

The article now has the fixes below. The explanation is kept here (RM0090, section "Advanced-control timers", TIMx_BDTR and TIMx_CR1).

1. **OSSR / OSSI.** They are not "inactive when MOE = 0 / idle state". OSSR (MOE = 1) and OSSI
   (MOE = 0) choose, for channels whose output is disabled, between "pin released" (0) and
   "driven to the inactive/idle level" (1). With OSSI = 0, as in the article, a break leaves the
   pins released (Hi-Z), not driven low: external pull-downs are needed for a defined state.
2. **Maximum dead time per CKD.** The table said 255 x t_DTS. DTG is not linear above 127: the
   maximum is (32 + 31) x 16 = 1008 x t_DTS (6.0 us at 168 MHz for CKD = 00, 12 us for 01, 24 us for 10).
3. **MOE and LOCK.** LOCK protects other BDTR fields (level 1: BKE, BKP, AOE, OISx; level 2 adds
   DTG, OSSR, OSSI), not MOE.
4. **`compute_dtg()`.** The range tests used `<=` with 127/127/63, so a request just above the
   largest value of a range (for instance 127.5 x t_DTS) fell into the next range with a negative
   offset (unsigned underflow). The tests are now `< 128`, `< 128 x 2`, `< 64 x 8`, and range 4
   saturates DTG[4:0] at 31. The text "beyond 255 x t_DTS" is now 127; the row "11x" is "110".
5. **Break filter.** BKF = 4 is f_SAMPLING = f_DTS/2 with N = 6, not "4 samples at f_DTS" (BKF = 3 is f_DTS, N = 8).
6. **Vector name.** On the F4 the break vector is shared with TIM9: `TIM1_BRK_TIM9_IRQHandler`.
   `TIM1_BRK_IRQHandler` is never linked to the vector table. The article also never set `BIE` or
   the NVIC line (done in the example).

Observations not changed in the article: with centre-aligned mode the period is 2 x ARR counts, so
ARR = 4200 gives exactly 20 kHz and the code's 4199 gives 20.002 kHz (duty 2100/4199 is also not exactly
50 %). The remark about a one-cycle glitch when MOE is written together with DTG on some F4
revisions is not in the RM and could not be confirmed; writing MOE last is good practice anyway.
`TIM1->CR1 &= ~TIM_CR1_DIR` has no effect in centre-aligned mode (DIR is read-only there).
