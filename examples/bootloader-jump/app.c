/*
 * Application started by the bootloader-jump example (STM32F401, linked at 0x08020000).
 * Article: https://blog.carrese.eu/articles/2026-12-03-cortex-m-bootloader-to-app-jump-intermittent-crash/
 *
 * First thing in main(): assert_reset_like_state() from the article checks that the bootloader
 * left no enabled or pending interrupt and no running SysTick behind.
 *   LED blinking evenly (500 ms) = clean hand-over
 *   LED steady on                = leftover state found (see `leak` with a debugger)
 * With the naive bootloader the leftover SysTick/TIM2 interrupts arrive before the application
 * has installed anything: here they hit the application's default handler (an endless loop), so
 * the LED never starts blinking at all. That is the "crashes only sometimes" of the article,
 * made deterministic.
 *
 * SystemInit() sets VTOR to 0x08020000 too (USER_VECT_TAB_ADDRESS, VECT_TAB_OFFSET in
 * CMakeLists.txt), so the application does not depend on the bootloader for it.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

static volatile uint32_t leak;

static void assert_reset_like_state(void)
{
    for (uint32_t i = 0U; i < (sizeof(NVIC->ISER) / sizeof(NVIC->ISER[0])); i++) {
        leak |= NVIC->ISER[i] | NVIC->ISPR[i];
    }
    leak |= SysTick->CTRL & (SysTick_CTRL_ENABLE_Msk | SysTick_CTRL_TICKINT_Msk);
    leak |= SCB->ICSR & (SCB_ICSR_PENDSTSET_Msk | SCB_ICSR_PENDSVSET_Msk);
    if (leak != 0U) {
        /* the article: __BKPT(0); without a debugger attached that would be a HardFault */
        led_init();
        led_on();
        for (;;) { }
    }
}

int main(void)
{
    assert_reset_like_state();
    led_init();
    for (;;) { led_blink(1, 500); }
}
