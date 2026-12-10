/*
 * EXTI at register level: dual-edge button interrupt with software debounce (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-11-stm32-exti-external-interrupt-register-level/
 *
 * button_interrupt_init() and EXTI15_10_IRQHandler() are the article's practical example
 * (PC13, both edges, 50 ms debounce with the DWT cycle counter); the DWT setup is the one from
 * the article's last section. main() mirrors the button state on the LED.
 *
 * Board: Nucleo-F401RE (or F411RE), 16 MHz HSI: blue button B1 on PC13 (active low), green LED
 * LD2 on PA5. The LED is on while the button is held.
 */
#include <stdint.h>
#include "stm32f4xx.h"

/* ---- Code from the article ---- */
void button_interrupt_init(void)
{
    /* Clock enable */
    RCC->AHB1ENR  |= RCC_AHB1ENR_GPIOCEN;
    RCC->APB2ENR  |= RCC_APB2ENR_SYSCFGEN;
    __DSB();                          /* ensure clock is active */

    /* PC13 input with pull-up */
    GPIOC->MODER &= ~(3U << 26);
    GPIOC->PUPDR &= ~(3U << 26);
    GPIOC->PUPDR |=  (1U << 26);

    /* EXTI13 source = Port C */
    SYSCFG->EXTICR[3] &= ~(0xFU << 4);
    SYSCFG->EXTICR[3] |=  (2U  << 4);

    /* Both edges */
    EXTI->IMR  |= (1U << 13);
    EXTI->RTSR |= (1U << 13);    /* rising — button release */
    EXTI->FTSR |= (1U << 13);    /* falling — button press */

    NVIC_EnableIRQ(EXTI15_10_IRQn);
    NVIC_SetPriority(EXTI15_10_IRQn, 5);
}

volatile uint32_t last_edge_time;
volatile uint8_t  button_pressed;

void EXTI15_10_IRQHandler(void)
{
    if (EXTI->PR & (1U << 13)) {
        EXTI->PR = (1U << 13);

        uint32_t now = DWT->CYCCNT;      /* cycle counter for timing */
        uint32_t delta = now - last_edge_time;

        if (delta > (16000000U / 1000 * 50)) {  /* > 50 ms debounce */
            last_edge_time = now;

            if (GPIOC->IDR & (1U << 13)) {
                /* Pin is high — button released */
                button_pressed = 0;
            } else {
                /* Pin is low — button pressed */
                button_pressed = 1;
            }
        }
    }
}

/* ---- Demo ---- */
int main(void)
{
    /* DWT cycle counter, as in "How I would approach this on a client project" */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;            /* LD2 = PA5 */
    __DSB();
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER5) | GPIO_MODER_MODER5_0;

    button_interrupt_init();

    for (;;) {
        if (button_pressed) GPIOA->BSRR = GPIO_BSRR_BS5;
        else                GPIOA->BSRR = GPIO_BSRR_BR5;
        __WFI();
    }
}
