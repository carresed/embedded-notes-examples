/*
 * Timer input capture: frequency and duty cycle of a PWM signal with TIM2 CH1 + CH2 on the same
 * input pin (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-01-stm32-timer-input-capture-frequency-duty-cycle/
 *
 * The "Code from the article" block is the dual-channel configuration and the ISR with the
 * duty-cycle computation. One change, marked "FIX": IC2 is mapped on TI1 with CC2S = 10; the
 * article first wrote CC2S = 01, which maps IC2 to TI2 (corrected in the article, see the README).
 * The rest is glue: clocks, the PA0 pin, the NVIC, and a test signal.
 *
 * Board: Black Pill (STM32F401) at 84 MHz (common/blackpill_clock.h), so TIM2/TIM4 run at 84 MHz.
 * BOARD: input on PA0 (TIM2_CH1, AF1; this is also the K0 button of the Black Pill).
 * Test signal: TIM4 CH1 on PB6 (AF2) generates the servo PWM of the article: 50 Hz, 1.5 ms pulse.
 * Wire PB6 to PA0 with a jumper wire.
 *
 * Result: `result` in the debugger shows period_ticks = 20000, high_ticks = 1500,
 * frequency_hz = 50.0, duty_cycle_pct = 7.5. The LED (PC13) turns on when the measurement is
 * within 1 % of that (self test), and stays off if the jumper is missing.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_clock.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */
typedef struct {
    uint32_t period_ticks;
    uint32_t high_ticks;
    float    frequency_hz;
    float    duty_cycle_pct;
} input_capture_result_t;

static volatile input_capture_result_t result = {0};
static uint32_t rising_a = 0, rising_b = 0;
static uint32_t falling = 0;
static uint8_t edge_seq = 0;  // 0 = wait rising, 1 = wait falling

void TIM2_IRQHandler(void) {
    if (TIM2->SR & TIM_SR_CC1IF) {          // Rising edge
        TIM2->SR = ~TIM_SR_CC1IF;
        rising_b = TIM2->CCR1;
        if (edge_seq == 0) {
            rising_a = rising_b;
            edge_seq = 1;                     // Now wait for falling
        } else {
            // Complete period: rising_a -> falling -> rising_b
            uint32_t period;
            if (rising_b >= rising_a)
                period = rising_b - rising_a;
            else
                period = (0xFFFF - rising_a) + rising_b + 1;

            uint32_t high;
            if (falling >= rising_a)
                high = falling - rising_a;
            else
                high = (0xFFFF - rising_a) + falling + 1;

            result.period_ticks = period;
            result.high_ticks   = high;
            result.frequency_hz = 1000000.0f / period;  // 1 MHz tick
            result.duty_cycle_pct = (float)high / period * 100.0f;

            rising_a = rising_b;
            edge_seq = 1;                     // Continue tracking
        }
    }
    if (TIM2->SR & TIM_SR_CC2IF) {          // Falling edge
        TIM2->SR = ~TIM_SR_CC2IF;
        falling = TIM2->CCR2;
    }
}

static void capture_init(void)
{
    // Same PSC and ARR as the single-channel setup
    TIM2->PSC = 83;                      // 1 us per tick
    TIM2->ARR = 0xFFFF;

    // CCMR1: IC1 on TI1 (rising), IC2 on TI1 (falling) -- TI1FP1 and TI1FP2
    TIM2->CCMR1 = TIM_CCMR1_CC1S_0      // CC1S=01: IC1 on TI1
                | TIM_CCMR1_CC2S_1;      // FIX: CC2S=10: IC2 on TI1 (the article's CC2S=01 maps IC2 to TI2)

    // CCER: CC1 rising, CC2 falling
    TIM2->CCER = TIM_CCER_CC1E           // CC1 rising, enable
               | TIM_CCER_CC2E           // CC2 enable
               | TIM_CCER_CC2P;          // CC2 falling edge

    // Enable both capture interrupts
    TIM2->DIER = TIM_DIER_CC1IE | TIM_DIER_CC2IE;

    TIM2->CR1 = TIM_CR1_CEN;
}
/* ---- End of the article's code ---- */

/* Test signal: TIM4 CH1 on PB6, 84 MHz / 84 = 1 MHz, period 20000 ticks, pulse 1500 ticks. */
static void test_signal_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;
    (void)RCC->APB1ENR;
    GPIOB->AFR[0] = (GPIOB->AFR[0] & ~(0xFu << 24)) | (2u << 24);        /* PB6 = AF2 (TIM4_CH1) */
    GPIOB->MODER  = (GPIOB->MODER & ~GPIO_MODER_MODER6) | GPIO_MODER_MODER6_1;
    TIM4->PSC   = 83;
    TIM4->ARR   = 19999;
    TIM4->CCR1  = 1500;
    TIM4->CCMR1 = (6u << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE;          /* PWM mode 1 */
    TIM4->CCER  = TIM_CCER_CC1E;
    TIM4->EGR   = TIM_EGR_UG;
    TIM4->CR1   = TIM_CR1_ARPE | TIM_CR1_CEN;
}

static void input_pin_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~0xFu) | 1u;                         /* PA0 = AF1 (TIM2_CH1) */
    GPIOA->MODER  = (GPIOA->MODER & ~GPIO_MODER_MODER0) | GPIO_MODER_MODER0_1;
}

int main(void)
{
    blackpill_clock_84mhz();
    led_init();
    input_pin_init();
    test_signal_init();
    capture_init();
    NVIC_SetPriority(TIM2_IRQn, 5);
    NVIC_EnableIRQ(TIM2_IRQn);

    for (;;) {
        /* Copy the volatile result with interrupts masked so period and duty belong together. */
        __disable_irq();
        float f = result.frequency_hz, d = result.duty_cycle_pct;
        __enable_irq();
        if (f > 49.5f && f < 50.5f && d > 7.4f && d < 7.6f) led_on(); else led_off();
    }
}
