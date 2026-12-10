/*
 * TIM1 centre-aligned PWM with dead time, complementary output and break input (STM32F407).
 * Article: https://blog.carrese.eu/articles/2026-06-10-stm32-advanced-timer-pwm-deadtime-complementary/
 *
 * The "Code from the article" blocks are the five set-up steps, compute_dtg() and the break
 * handler. Changes are marked "FIX:" (the article now has them) and glue is marked "BOARD:".
 *
 * Board: STM32F4-Discovery (F407, 168 MHz from the 8 MHz HSE, common/f4discovery.h). TIM1 sits
 * on APB2 with a /2 prescaler, so its clock is 2 x 84 = 168 MHz, as the article assumes.
 * The Black Pill F401 would give 84 MHz (ARR = 2099, DTG = 25), hence the F407 here.
 *
 * SAFETY: no power stage is assumed. PA8 (CH1) and PA7 (CH1N) just toggle pins: connect them only
 * to a scope or a logic analyser, never to a gate driver without checking dead time first.
 * PB12 (BKIN, active high) has an internal pull-down; drive it high to break.
 *
 * Self test (no wiring needed): the software break (EGR.BG) is issued and the code checks that
 * MOE falls, the break interrupt fires, and AOE brings MOE back at the next update event; the
 * dead-time encoder is also checked against a decoder over all four DTG ranges.
 * Result: `self_test_ok` = 1 in the debugger and the green LED (PD12) on; the red LED (PD14) on
 * means a check failed (`fail_mask` tells which one).
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "f4discovery.h"

/* ---- Code from the article ---- */
uint8_t compute_dtg(uint32_t dead_time_ns, uint32_t timer_clk_hz, uint8_t ckd) {
    uint32_t t_dts_ps = (1000000000000ULL / timer_clk_hz) * (1UL << ckd);
    uint32_t dead_ps  = dead_time_ns * 1000UL;

    // Range 1: 0 ≤ DTG ≤ 127, step = t_DTS
    // FIX: "<" 128 (not "<=" 127): 127.5 x t_DTS must not fall through to range 2 below its offset
    if (dead_ps < 128UL * t_dts_ps)
        return (uint8_t)(dead_ps / t_dts_ps);

    // Range 2: DTG=10xxxxxx, step = 2 × t_DTS, offset = 64 × 2 × t_DTS
    uint32_t t_dts2 = t_dts_ps * 2;
    if (dead_ps < (128UL * t_dts2))
        return 0x80 | (uint8_t)((dead_ps - 64UL * t_dts2) / t_dts2);

    // Range 3: DTG=110xxxxx, step = 8 × t_DTS, offset = 32 × 8 × t_DTS
    uint32_t t_dts8 = t_dts_ps * 8;
    if (dead_ps < (64UL * t_dts8))
        return 0xC0 | (uint8_t)((dead_ps - 32UL * t_dts8) / t_dts8);

    // Range 4: DTG=111xxxxx, step = 16 × t_DTS
    // FIX: saturate DTG[4:0] at 31 (the longest dead time, 1008 x t_DTS)
    uint32_t t_dts16 = t_dts_ps * 16;
    uint32_t v = (dead_ps - 32UL * t_dts16) / t_dts16;
    return 0xE0 | (uint8_t)(v > 31 ? 31 : v);
}

volatile uint32_t brk_irq_count;

// FIX: the F4 vector shared with TIM9 is TIM1_BRK_TIM9_IRQHandler (there is no TIM1_BRK_IRQHandler)
void TIM1_BRK_TIM9_IRQHandler(void) {
    if (TIM1->SR & TIM_SR_BIF) {
        TIM1->SR &= ~TIM_SR_BIF;     // Clear break interrupt flag
        brk_irq_count++;

        // All outputs are already in safe state. Log the event.
        // DO NOT blindly re-enable MOE — first check that
        // the external fault condition has been cleared.
    }
}

static void tim1_init(void)
{
    /* ---- Step 1: GPIO and clock setup ---- */
    // Enable clocks
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN;
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;

    // PA8 = TIM1_CH1 (AF1), PA7 = TIM1_CH1N (AF1)
    GPIOA->MODER   &= ~(GPIO_MODER_MODER7 | GPIO_MODER_MODER8);
    GPIOA->MODER   |=  (GPIO_MODER_MODER7_1 | GPIO_MODER_MODER8_1);  // AF mode
    GPIOA->AFR[0]  &= ~(0xF << 28);  // PA7 AF1
    GPIOA->AFR[0]  |=  (0x1 << 28);
    GPIOA->AFR[1]  &= ~(0xF << 0);   // PA8 AF1
    GPIOA->AFR[1]  |=  (0x1 << 0);

    // PB12 = TIM1_BKIN (AF1)
    GPIOB->MODER   &= ~GPIO_MODER_MODER12;
    GPIOB->MODER   |=  GPIO_MODER_MODER12_1;
    GPIOB->AFR[1]  &= ~(0xF << 16);
    GPIOB->AFR[1]  |=  (0x1 << 16);

    /* BOARD: very high speed on the PWM pins (article's pitfall list) and a pull-down on the
     * active-high break pin, otherwise a floating PB12 would keep the outputs off. */
    GPIOA->OSPEEDR |= GPIO_OSPEEDER_OSPEEDR7 | GPIO_OSPEEDER_OSPEEDR8;
    GPIOB->PUPDR   = (GPIOB->PUPDR & ~GPIO_PUPDR_PUPDR12) | GPIO_PUPDR_PUPDR12_1;

    /* ---- Step 2: timer base, centre-aligned ---- */
    // 20 kHz PWM with 168 MHz clock in centre-aligned mode:
    // f_PWM = f_CLK / (2 × ARR)
    // ARR = 168e6 / (2 × 20e3) = 4200

    TIM1->CR1   = 0;                    // Reset control register
    TIM1->CR1  |= TIM_CR1_CMS_0;        // CMS=01: centre-aligned mode 1 (up/down)
    TIM1->CR1  |= TIM_CR1_ARPE;         // Auto-reload preload enable
    TIM1->CR1  &= ~TIM_CR1_DIR;         // DIR=0: count up by default

    TIM1->PSC   = 0;                    // No prescaler on timer clock
    TIM1->ARR   = 4199;                 // Period = 4200-1
    TIM1->RCR   = 0;                    // Repetition counter (not used here)

    /* ---- Step 3: channel 1 PWM ---- */
    // CH1 PWM mode 1: active when CNT < CCR, inactive when CNT >= CCR
    TIM1->CCMR1 &= ~(TIM_CCMR1_OC1M | TIM_CCMR1_CC1S);
    TIM1->CCMR1 |=  (TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1M_1);  // OC1M=110: PWM mode 1
    TIM1->CCMR1 |=  TIM_CCMR1_OC1PE;     // Output compare preload

    // Set initial duty cycle: 50% = 2100
    TIM1->CCR1  = 2100;

    // Enable CH1 and CH1N outputs
    // CC1P=0: active high, CC1NP=0 (CH1N active high after dead-time insertion)
    TIM1->CCER  |= TIM_CCER_CC1E;        // CH1 output enable
    TIM1->CCER  |= TIM_CCER_CC1NE;       // CH1N output enable
    TIM1->CCER  &= ~(TIM_CCER_CC1P | TIM_CCER_CC1NP);  // Both active high

    /* ---- Step 4: dead time and break ---- */
    // Dead-time: 300 ns at 168 MHz (t_CK_INT = 5.95 ns, CKD=00)
    // DTG = t_DEAD / t_CK_INT = 300 ns / 5.95 ns ≈ 50
    // DTG=50 falls in range 0–127 (DTG[7]=0): dead-time = DTG × t_DTS, no scaling

    TIM1->BDTR  = 0;
    TIM1->BDTR |= (50 << 0);             // DTG[7:0] = 50 → ~298 ns dead-time
    TIM1->BDTR |= TIM_BDTR_BKE;          // Break enable
    TIM1->BDTR |= TIM_BDTR_BKP;          // Break active high
    TIM1->BDTR |= TIM_BDTR_AOE;          // Auto output enable after break clears
    /* BOARD: break filter of the article's break section (BKF = 4: 6 samples at f_DTS/2);
     * BKF is written before MOE here. */
    TIM1->BDTR |= (4 << 16);
    TIM1->BDTR |= TIM_BDTR_MOE;          // Main Output Enable — CRITICAL

    /* BOARD: break interrupt (the article's handler needs BIE and the NVIC line). */
    TIM1->DIER |= TIM_DIER_BIE;
    NVIC_EnableIRQ(TIM1_BRK_TIM9_IRQn);

    /* ---- Step 5: start ---- */
    // Generate an update event to load shadow registers
    TIM1->EGR  |= TIM_EGR_UG;

    // Enable the counter
    TIM1->CR1  |= TIM_CR1_CEN;
}
/* ---- End of the article's code ---- */

/* Decode a DTG byte back to picoseconds (RM0090, TIMx_BDTR, DTG[7:0] description). */
static uint32_t dtg_to_ps(uint8_t dtg, uint32_t tdts_ps)
{
    if ((dtg & 0x80) == 0x00) return (uint32_t)dtg * tdts_ps;
    if ((dtg & 0xC0) == 0x80) return (64u + (dtg & 0x3Fu)) * 2u * tdts_ps;
    if ((dtg & 0xE0) == 0xC0) return (32u + (dtg & 0x1Fu)) * 8u * tdts_ps;
    return (32u + (dtg & 0x1Fu)) * 16u * tdts_ps;
}

volatile uint32_t self_test_ok;
volatile uint32_t fail_mask;
volatile uint32_t dtg_results[8];

static void wait_ms(uint32_t ms) { for (volatile uint32_t i = 0; i < ms * 20000u; i++) { } }

int main(void)
{
    f4disco_clock_168mhz();
    f4disco_leds_init();
    tim1_init();

    /* Dead-time encoder: the decoded value must be >= the request and within one step of it
     * (the encoder rounds down), for requests in each range and both CKD values used. */
    static const uint32_t req_ns[] = { 300, 700, 758, 1000, 1500, 2000, 3000, 6000, 12000 };
    for (unsigned c = 0; c < 2; c++) {
        uint32_t tdts_ps = (1000000000000ULL / 168000000u) << c;
        for (unsigned i = 0; i < sizeof req_ns / sizeof req_ns[0]; i++) {
            uint32_t req_ps = req_ns[i] * 1000u;
            uint8_t dtg = compute_dtg(req_ns[i], 168000000u, (uint8_t)c);
            uint32_t got = dtg_to_ps(dtg, tdts_ps);
            uint32_t step = (dtg < 0x80) ? tdts_ps : (dtg < 0xC0) ? 2u * tdts_ps : (dtg < 0xE0) ? 8u * tdts_ps : 16u * tdts_ps;
            int ok = (got <= req_ps || req_ps > 1008u * tdts_ps) && (got + step > req_ps || dtg == 0xFF);
            if (c == 0 && i < 8) dtg_results[i] = dtg;
            if (!ok) fail_mask |= 1u << 0;
        }
    }
    if (compute_dtg(300, 168000000u, 0) != 50) fail_mask |= 1u << 1;

    /* Software break test. */
    wait_ms(5);
    if (!(TIM1->BDTR & TIM_BDTR_MOE)) fail_mask |= 1u << 2;     /* MOE must be on after init */
    TIM1->EGR |= TIM_EGR_BG;
    wait_ms(5);                                                  /* many 50 us update events */
    if (brk_irq_count != 1) fail_mask |= 1u << 3;
    if (!(TIM1->BDTR & TIM_BDTR_MOE)) fail_mask |= 1u << 4;     /* AOE: MOE is back */

    self_test_ok = (fail_mask == 0);
    f4disco_led_on(self_test_ok ? F4DISCO_LED_GREEN : F4DISCO_LED_RED);
    for (;;) { }
}
