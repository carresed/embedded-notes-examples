/*
 * STM32 Clock Security System (CSS): detect an HSE failure and fall back to HSI (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-16-stm32-clock-security-system-css/
 *
 * Board: Black Pill (STM32F401, 25 MHz HSE). The program runs at 84 MHz from HSE + PLL, enables
 * CSS, then blinks the LED (PC13) every 500 ms from SysTick. When CSS fires, the NMI handler from
 * the article runs: it clears CSSF, switches off the PLL, sets 0 wait states, reprograms USART2
 * and SysTick for the 16 MHz HSI and sets `css_triggered`. The main loop then blinks fast (100 ms),
 * so the LED shows that recovery worked and the timebase was reconfigured correctly.
 *
 * The failure itself cannot be produced from software (the oscillator must really stop), and
 * the example does nothing risky to cause it. Two ways to look at the result:
 *   css-hse-failure          - the real thing. Run it, then stop the crystal in a controlled way
 *                              (see the README). Expected: slow blink -> fast blink, and on USART2
 *                              TX (PA2, 115200 8N1) "HSE ok" then "CSS: running on HSI".
 *   css-hse-failure-nmitest  - after 3 s a software-pended NMI (SCB->ICSR NMIPENDSET) enters the
 *                              same handler with CSSF clear. The handler recognises that it is not
 *                              a CSS event and leaves the clocks alone. Expected: slow blink, then
 *                              the LED stays on (steady) when `nmi_other` = 1 and no clock change.
 *
 * Debugger: css_triggered, nmi_other, SystemCoreClock, (RCC->CFGR >> 2) & 3 (SWS: 0 = HSI, 2 = PLL).
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_clock.h"
#include "blackpill_led.h"

static volatile uint32_t ms_ticks;
volatile uint32_t nmi_other;                 /* NMIs that were not CSS (software test) */
void SysTick_Handler(void) { ms_ticks++; }

/* BOARD: the article leaves reconfigure_peripherals_for_hsi() to the application. Here: SysTick
   (core clock source), so that the 1 kHz timebase and the LED timing survive the fallback. */
static void reconfigure_peripherals_for_hsi(void)
{
    SysTick->LOAD = 16000000u / 1000u - 1u;
    SysTick->VAL  = 0u;
    SystemCoreClockUpdate();                 /* reads RCC: SystemCoreClock = 16000000 */
}

/* ---- Code from the article ---- */
volatile uint32_t css_triggered = 0;

void NMI_Handler(void)
{
    /* BOARD/FIX: an NMI can have other causes (here: the software test). Only touch the clocks when
       CSSF says the clock security system fired; otherwise the code below would zero the flash
       wait states while still running at 84 MHz. */
    if (!(RCC->CIR & RCC_CIR_CSSF)) {
        nmi_other++;
        return;
    }
    /* The article's handler continues here. */

    if (RCC->CIR & RCC_CIR_CSSF) {
        RCC->CIR = RCC_CIR_CSSC;      /* clear flag */
        css_triggered = 1;
    }

    /* HSE has failed — hardware already switched to HSI (16 MHz) */
    RCC->CR &= ~(RCC_CR_PLLON | RCC_CR_CSSON);

    /* Flash wait states: 0 WS for 16 MHz HSI */
    FLASH->ACR &= ~FLASH_ACR_LATENCY;

    /* Reconfigure USART2 baud for 16 MHz */
    USART2->BRR = 8000000 / 115200;   /* APB1 = HSI / 2 (PPRE1 is still /2) */

    /* BOARD: stands for "reconfigure peripherals" of the first listing in the article. */
    reconfigure_peripherals_for_hsi();

    /* Notify main loop */
    __DSB();
}
/* ---- End of the article's code ---- */

static void usart2_init(uint32_t pclk1)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    (void)RCC->APB1ENR;
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER2) | GPIO_MODER_MODER2_1;     /* PA2 = AF7 */
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~GPIO_AFRL_AFSEL2) | (7u << GPIO_AFRL_AFSEL2_Pos);
    USART2->BRR = (pclk1 + 115200u / 2u) / 115200u;
    USART2->CR1 = USART_CR1_TE | USART_CR1_UE;
}

static void usart2_puts(const char *s)
{
    while (*s) {
        while (!(USART2->SR & USART_SR_TXE)) { }
        USART2->DR = (uint8_t)*s++;
    }
    while (!(USART2->SR & USART_SR_TC)) { }
}

int main(void)
{
    led_init();

    /* BOARD: 84 MHz from the 25 MHz crystal (the article's PLLCFGR is for an 8 MHz crystal). */
    blackpill_clock_84mhz();

    /* Enable CSS after the system clock is stable on PLL from HSE */
    RCC->CR |= RCC_CR_CSSON;

    SysTick_Config(SystemCoreClock / 1000u);
    usart2_init(BLACKPILL_PCLK1_HZ);
    usart2_puts("HSE ok\r\n");

    uint32_t next = 500u, period = 500u, reported = 0u;
    for (;;) {
        if (ms_ticks >= next) {
            next += period;
            if (GPIOC->ODR & GPIO_ODR_OD13) led_on(); else led_off();
        }
        if (css_triggered) {
            period = 100u;                              /* fast blink = running on HSI */
            if (!reported) {
                reported = 1u;
                usart2_puts("CSS: running on HSI\r\n");
            }
            /* In production: save fault log, switch to safe mode,
             * or attempt HSE restart (with debounce) */
        }
#ifdef CSS_TEST_SOFT_NMI
        if (ms_ticks >= 3000u && nmi_other == 0u) {
            SCB->ICSR = SCB_ICSR_NMIPENDSET_Msk;        /* NMI without CSSF: the handler must ignore it */
            __DSB();
        }
        if (nmi_other != 0u) {                          /* pass: handler ran, clocks untouched */
            if (((RCC->CFGR & RCC_CFGR_SWS) == RCC_CFGR_SWS_PLL) && !css_triggered) {
                led_on();
                usart2_puts("NMI test: pass\r\n");
                for (;;) { }
            }
            led_blink(10, 50);                          /* fail: flicker */
        }
#endif
    }
}
