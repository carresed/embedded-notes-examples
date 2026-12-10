/*
 * Jump from the application to the STM32 system-memory bootloader (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-17-stm32-system-bootloader-uart-dfu/
 *
 * Board: Black Pill (STM32F401, 25 MHz HSE, user button K0 on PA0 to ground, USB-C on PA11/PA12).
 * The application runs at 84 MHz and blinks the LED (PC13) slowly. Pressing K0 (or, in the
 * -auto target, 5 s after reset) blinks the LED 5 times fast, then jumps to the system memory
 * at 0x1FFF0000, where the ROM bootloader (USART / I2C / SPI / USB DFU) runs.
 *
 * How to see it: after the jump the LED is off and does not blink, and the board enumerates as
 * a USB device 0483:df11 ("STM32 BOOTLOADER", `dfu-util -l`, `lsusb`).
 * Reversible: the jump changes nothing in flash or option bytes. A reset (the NRST button, or
 * power cycle) with BOOT0 low starts this application again. BOOT0 is not touched.
 *
 * The article's jump_to_bootloader() is below, unchanged but for the corrections described in
 * the README. It assumes the chip is in a reset-like state, which the article's prose promises
 * ("reconfigures the system clock back to HSI") but its code does not do, so
 * prepare_for_bootloader() does it before the call.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_clock.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */
/* Jump to System Memory bootloader from user application */
void jump_to_bootloader(void) {
    /* 1. Disable global interrupts */
    __disable_irq();

    /* 2. Disable all peripheral clocks (except SYSCFG) */
    RCC->CIR = 0;
    RCC->AHB1ENR = 0;
    RCC->APB1ENR = 0;
    RCC->APB2ENR = RCC_APB2ENR_SYSCFGEN;  /* SYSCFG stays clocked: MEMRMP below needs it */

    /* 3. Reset the SysTick timer to prevent early interrupt */
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL = 0;

    /* 4. Remap System Memory at address 0x00000000 */
    SYSCFG->MEMRMP = 0x01;  /* remap System Flash to 0x0000 */

    /* 5. Set the main stack pointer from bootloader's vector table */
    uint32_t boot_addr = 0x1FFF0000;  /* System Memory base (F4) */
    /* ^^ This address varies by family — check AN2606! */
    uint32_t msp = *(volatile uint32_t *)boot_addr;
    uint32_t pc = *(volatile uint32_t *)(boot_addr + 4);

    /* 6. Load MSP and jump in one asm block: once MSP changes, compiled code must not touch the stack (locals, at -O0) */
    __asm volatile ("msr msp, %0\n\t"
                    "bx   %1\n\t"
                    : : "r" (msp), "r" (pc) : );

    /* Never returns */
}
/* ---- End of the article's code ---- */

/* BOARD/NOTE: bring the chip back to what the ROM code expects (reset state), see the README. */
static void prepare_for_bootloader(void)
{
    __disable_irq();

    /* System clock back to HSI, PLL/HSE/CSS off, 0 wait states (RM0368: reset values) */
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) { }
    RCC->CFGR = 0;                                  /* SW = HSI, all prescalers /1 */
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) { }
    RCC->CR &= ~(RCC_CR_PLLON | RCC_CR_CSSON | RCC_CR_HSEON);
    FLASH->ACR = 0;

    /* Peripherals used here back to their reset state (GPIOA, GPIOC) */
    RCC->AHB1RSTR = RCC_AHB1RSTR_GPIOARST | RCC_AHB1RSTR_GPIOCRST;
    RCC->AHB1RSTR = 0;

    /* No enabled or pending interrupt left, vector table at its reset value */
    for (uint32_t i = 0; i < sizeof(NVIC->ICER) / sizeof(NVIC->ICER[0]); i++) {
        NVIC->ICER[i] = 0xFFFFFFFFu;
        NVIC->ICPR[i] = 0xFFFFFFFFu;
    }
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
    SCB->VTOR = 0;
    __DSB();
    __ISB();
}

static void button_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;
    GPIOA->MODER &= ~GPIO_MODER_MODER0;                       /* input */
    GPIOA->PUPDR = (GPIOA->PUPDR & ~GPIO_PUPDR_PUPD0) | GPIO_PUPDR_PUPD0_0;   /* pull-up */
}

/* Polled 1 ms delays from SysTick at 84 MHz (no interrupt, so nothing is left pending). */
static void ms(uint32_t n)
{
    SysTick->LOAD = BLACKPILL_HCLK_HZ / 1000u - 1u;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    while (n--) {
        while (!(SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk)) { }
    }
    SysTick->CTRL = 0;
}

int main(void)
{
    blackpill_clock_84mhz();
    led_init();
    button_init();

    for (uint32_t t = 0; ; t++) {
        led_on();  ms(500);
        led_off(); ms(500);                                   /* 1 s per loop */
        int go = !(GPIOA->IDR & GPIO_IDR_ID0);                /* K0 pressed = low */
#ifdef JUMP_AFTER_5S
        go = (t >= 5u);
#else
        (void)t;
#endif
        if (go) {
            for (int i = 0; i < 5; i++) { led_on(); ms(100); led_off(); ms(100); }
            prepare_for_bootloader();
            jump_to_bootloader();
        }
    }
}
