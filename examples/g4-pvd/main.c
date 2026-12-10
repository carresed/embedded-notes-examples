/*
 * PVD (programmable voltage detector) interrupt on EXTI line 16 (STM32G474).
 * Article: https://blog.carrese.eu/articles/2026-06-27-stm32-pvd-programmable-voltage-detector/
 *
 * The "Code from the article" block is the step-by-step configuration (PWR clock, PLS = LEV6,
 * PVDE, EXTI line 16 on both edges, NVIC) and the ISR that reads PVDO, as corrected on 2026-12-10
 * (LEV6 instead of LEV7, which on the G4 is the external PVD_IN pin; edge comments).
 * The article's emergency actions (save state, park actuators, restore) are not defined there;
 * here they are counters and a flag (marked EXAMPLE).
 *
 * Board: NUCLEO-G474RE, 16 MHz HSI, LD2 on PA5, VDD = 3.3 V.
 * How to see the result:
 *  - With VDD at 3.3 V the PVD never fires (LEV6 is about 2.95 V rising / 2.84 V falling), so
 *    the real brown-out path can only be exercised by lowering VDD below ~2.8 V with an
 *    adjustable supply (power the board through its 3V3 pin without the on-board regulator;
 *    see the board manual for the jumpers) or by watching PVDO in the debugger.
 *  - Without that, SWIER1 line 16 is raised once in main() to prove the EXTI/NVIC path: the ISR
 *    runs, finds PVDO = 0 and takes the "restored" branch (restored_count = 1).
 *  - Debugger: brownout_count, restored_count, PWR->SR2 bit 11 (PVDO). LED on while PVDO = 1.
 */
#include <stdint.h>
#include "stm32g4xx.h"

#define LED_PIN 5U /* LD2 = PA5 */

volatile uint32_t brownout_count;  /* EXAMPLE */
volatile uint32_t restored_count;  /* EXAMPLE */
volatile uint32_t power_ok;        /* EXAMPLE: 1 = normal operation */

/* EXAMPLE: stand-ins for the article's undefined helpers */
static void emergency_actions(void)
{
    brownout_count++;
    power_ok = 0;
    GPIOA->BSRR = 1U << LED_PIN;              /* LED on: VDD below threshold */
}
static void restore_normal_operation(void)
{
    restored_count++;
    power_ok = 1;
    GPIOA->BSRR = 1U << (LED_PIN + 16U);      /* LED off */
}

/* ---- Code from the article ---- */
static void pvd_init(void)
{
    // 1. Enable the PVD clock (PWR is always in APB1 clock domain)
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;

    // 2. Configure threshold to LEV6 (2.95 V rising) and enable PVD
    PWR->CR2 &= ~PWR_CR2_PLS_Msk;            // Clear threshold bits
    PWR->CR2 |= PWR_CR2_PLS_LEV6;            // Select LEV6   FIX: LEV7 = external PVD_IN on the G4
    PWR->CR2 |= PWR_CR2_PVDE;                // Enable PVD

    // 3. Connect PVD output to EXTI line 16
    EXTI->IMR1  |= EXTI_IMR1_IM16;           // Unmask interrupt on line 16
    EXTI->RTSR1 |= EXTI_RTSR1_RT16;          // Rising edge of PVDO: VDD falls below threshold
    EXTI->FTSR1 |= EXTI_FTSR1_FT16;          // Falling edge of PVDO: VDD rises above threshold

    // 4. Enable NVIC interrupt for PVD
    NVIC_SetPriority(PVD_PVM_IRQn, 3);
    NVIC_EnableIRQ(PVD_PVM_IRQn);
}

void PVD_PVM_IRQHandler(void)
{
    // Clear the EXTI pending flag
    EXTI->PR1 |= EXTI_PR1_PIF16;

    // Read the PVDO flag: 1 = VDD below threshold, 0 = VDD above threshold
    if (PWR->SR2 & PWR_SR2_PVDO)
    {
        // VDD dropped below threshold — emergency actions
        emergency_actions();          /* EXAMPLE: the article lists save/commit/park here */
    }
    else
    {
        // VDD rose above threshold — power restored
        restore_normal_operation();
    }
}
/* ---- End of the article's code ---- */

int main(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    (void)RCC->AHB2ENR;
    GPIOA->MODER = (GPIOA->MODER & ~(3U << (LED_PIN * 2))) | (1U << (LED_PIN * 2));

    power_ok = 1;
    pvd_init();

    /* EXAMPLE: software-trigger line 16 once to exercise EXTI + NVIC + ISR without lowering VDD. */
    EXTI->SWIER1 |= EXTI_SWIER1_SWI16;

    for (;;) {
        __WFI();
    }
}
