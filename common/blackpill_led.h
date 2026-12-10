/* On-board LED of the WeAct Black Pill (STM32F401/F411): PC13, active low. */
#ifndef BLACKPILL_LED_H
#define BLACKPILL_LED_H
#include "stm32f4xx.h"

static inline void led_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;                         /* let the clock enable settle */
    GPIOC->BSRR = GPIO_BSRR_BS13;               /* off */
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODER13) | GPIO_MODER_MODER13_0;
}
static inline void led_on(void)  { GPIOC->BSRR = GPIO_BSRR_BR13; }
static inline void led_off(void) { GPIOC->BSRR = GPIO_BSRR_BS13; }

/* Busy-wait delay, roughly calibrated for the 16 MHz HSI at -O0..-Os (not precise). */
static inline void delay_ms(uint32_t ms)
{
    for (volatile uint32_t i = 0; i < ms * 1600u; i++) { }
}

/* Blink n times with the given on/off time. */
static inline void led_blink(uint32_t n, uint32_t ms)
{
    while (n--) { led_on(); delay_ms(ms); led_off(); delay_ms(ms); }
}
#endif
