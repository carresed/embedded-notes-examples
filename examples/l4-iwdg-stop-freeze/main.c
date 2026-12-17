/*
 * STM32L4: the IWDG in Stop mode and under the debugger, DBGMCU freeze bit vs FLASH_OPTR (STM32L476).
 * Article: https://carrese.eu/blog/articles/2026-12-15-stm32l4-iwdg-reset-stop-standby-debug-freeze/
 *
 * The program reads the state of the two freeze mechanisms (the article's wdg_read_state()),
 * starts the IWDG with a 1 s timeout, waits 3 s feeding it (time to attach a debugger), then
 * enters Stop 1 with the user button (EXTI13) as the only wake-up source, which comes later than
 * the IWDG timeout unless you press it within a second.
 *   - FLASH_OPTR.IWDG_STOP = 1 (factory default, counter running in Stop): the IWDG resets the
 *     MCU about 1 s into Stop. The next boot sees RCC_CSR_IWDGRSTF plus a marker kept in SRAM
 *     (survives an IWDG reset), reports it and stays in Run, so it does not reset-loop.
 *   - IWDG_STOP = 0 (frozen): the MCU sleeps until B1 is pressed, then reports and stays in Run.
 * Nothing in this program writes the option bytes: the article's option-byte function is
 * compiled only if I_UNDERSTAND_THIS_IS_IRREVERSIBLE is defined, which no build here does.
 *
 * Board: Nucleo-L476RG, 4 MHz MSI (reset default). LD2 = PA5, B1 = PC13 (low when pressed).
 *   LD2 blinks at 5 Hz for 3 s at start (start window), then:
 *   fast triple blink, pause   = last reset was the IWDG while in Stop (the symptom)
 *   steady 2 Hz blinking       = woke from Stop with B1, IWDG still being fed
 * Debugger: wdg_state (live freeze configuration), result.*. In Stop the SWD link is lost (the
 * DBG_STOP bit is not set); to reflash, use "connect under reset" or wait for the 3 s start window.
 */
#include <stdint.h>
#include <stdbool.h>
#include "stm32l4xx.h"

/* ---- Code from the article ---- */
typedef struct {
    bool iwdg_hw;        /* IWDG_SW = 0: starts at power-on     */
    bool frozen_in_stop; /* IWDG_STOP = 0                       */
    bool frozen_in_stby; /* IWDG_STDBY = 0                      */
    bool dbg_freeze;     /* DBG_IWDG_STOP = 1                   */
    bool iwdg_reset;     /* last reset was an IWDG reset        */
} wdg_state_t;

wdg_state_t wdg_read_state(void)
{
    uint32_t optr = FLASH->OPTR;
    wdg_state_t s = {
        .iwdg_hw        = (optr & FLASH_OPTR_IWDG_SW)    == 0U,
        .frozen_in_stop = (optr & FLASH_OPTR_IWDG_STOP)  == 0U,
        .frozen_in_stby = (optr & FLASH_OPTR_IWDG_STDBY) == 0U,
        .dbg_freeze     = (DBGMCU->APB1FZR1 & DBGMCU_APB1FZR1_DBG_IWDG_STOP) != 0U,
        .iwdg_reset     = (RCC->CSR & RCC_CSR_IWDGRSTF) != 0U,
    };
    return s;
}

/* Fix 1: debug freeze from code. */
static void debug_freeze_iwdg(void)
{
#ifdef DEBUG
    /* BOARD: no HAL here, so the register form the article gives as equivalent of
       __HAL_DBGMCU_FREEZE_IWDG() */
    DBGMCU->APB1FZR1 |= DBGMCU_APB1FZR1_DBG_IWDG_STOP;
#endif
}

/* Fix 2: option bytes. Never compiled in this repository (writes FLASH_OPTR, then resets). */
#ifdef I_UNDERSTAND_THIS_IS_IRREVERSIBLE
#include "hal_shim.h"
/* Freeze the IWDG in Stop and Standby, leave IWDG_SW (HW/SW) untouched. */
HAL_StatusTypeDef wdg_option_bytes_ensure_frozen(void)
{
    if ((FLASH->OPTR & (FLASH_OPTR_IWDG_STOP | FLASH_OPTR_IWDG_STDBY)) == 0U) {
        return HAL_OK;                 /* already frozen: no write, no reset */
    }
    FLASH_OBProgramInitTypeDef ob = {0};
    ob.OptionType = OPTIONBYTE_USER;
    ob.USERType   = OB_USER_IWDG_STOP | OB_USER_IWDG_STDBY;
    ob.USERConfig = OB_IWDG_STOP_FREEZE | OB_IWDG_STDBY_FREEZE; /* both 0 */
    HAL_StatusTypeDef st = HAL_FLASH_Unlock();
    if (st != HAL_OK) return st;
    st = HAL_FLASH_OB_Unlock();
    if (st == HAL_OK) st = HAL_FLASHEx_OBProgram(&ob);
    if (st == HAL_OK) st = HAL_FLASH_OB_Launch();  /* resets the MCU on success */
    (void)HAL_FLASH_OB_Lock();
    (void)HAL_FLASH_Lock();
    return st;
}
#endif
/* ---- End of the article's code ---- */

/* ---- Glue: everything below is not in the article ---- */
#define STOP_MAGIC 0x57A9F00Du

volatile wdg_state_t wdg_state;
struct { uint32_t csr; uint32_t iwdg_reset_in_stop; uint32_t woke_by_button; } volatile result;
__attribute__((section(".noinit"))) static volatile uint32_t stop_marker;   /* survives an IWDG reset */

static void delay_ms(uint32_t ms)              /* SysTick polling, 4 MHz core clock */
{
    SysTick->LOAD = 4000u - 1u;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    while (ms--) {
        while (!(SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk)) { }
    }
}

static void led_set(bool on)
{
    GPIOA->BSRR = on ? GPIO_BSRR_BS5 : GPIO_BSRR_BR5;     /* BOARD: LD2 = PA5, active high */
}

static void iwdg_start_1s(void)                /* LSI 32 kHz / 8 = 4 kHz, reload 3999 */
{
    IWDG->KR = 0xCCCC;
    IWDG->KR = 0x5555;
    IWDG->PR = 1;                              /* divider 8 */
    IWDG->RLR = 3999;
    while (IWDG->SR) { }
    IWDG->KR = 0xAAAA;
}
static inline void iwdg_feed(void) { IWDG->KR = 0xAAAA; }

void EXTI15_10_IRQHandler(void)
{
    EXTI->PR1 = EXTI_PR1_PIF13;                /* clear the pending flag */
}

static void enter_stop1_wait_for_button(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;
    SYSCFG->EXTICR[3] = (SYSCFG->EXTICR[3] & ~SYSCFG_EXTICR4_EXTI13) | SYSCFG_EXTICR4_EXTI13_PC;
    EXTI->FTSR1 |= EXTI_FTSR1_FT13;
    EXTI->PR1 = EXTI_PR1_PIF13;
    EXTI->IMR1 |= EXTI_IMR1_IM13;
    NVIC_EnableIRQ(EXTI15_10_IRQn);

    PWR->CR1 = (PWR->CR1 & ~PWR_CR1_LPMS) | PWR_CR1_LPMS_STOP1;
    SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
    stop_marker = STOP_MAGIC;
    __DSB();
    __WFI();
    SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
    stop_marker = 0;
}

int main(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    (void)RCC->APB1ENR1;
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODE5) | GPIO_MODER_MODE5_0;   /* PA5 output */

    debug_freeze_iwdg();
    wdg_state_t s = wdg_read_state();          /* before the reset flags are cleared */
    wdg_state = s;
    result.csr = RCC->CSR;
    RCC->CSR |= RCC_CSR_RMVF;
    if (s.iwdg_reset && stop_marker == STOP_MAGIC) {
        result.iwdg_reset_in_stop = 1;
    }
    stop_marker = 0;

#ifdef I_UNDERSTAND_THIS_IS_IRREVERSIBLE
    (void)wdg_option_bytes_ensure_frozen();    /* resets the MCU after writing FLASH_OPTR */
#endif

    iwdg_start_1s();
    for (int i = 0; i < 30; i++) {             /* 3 s start window: a debugger can always attach */
        led_set((i & 1) == 0);
        delay_ms(100);
        iwdg_feed();
    }
    led_set(false);

    if (!result.iwdg_reset_in_stop) {
        enter_stop1_wait_for_button();         /* wake-up: B1 only, later than the 1 s timeout */
        result.woke_by_button = 1;
    }

    for (;;) {                                 /* report forever, IWDG fed: nothing resets */
        if (result.iwdg_reset_in_stop) {
            for (int i = 0; i < 3; i++) { led_set(true); delay_ms(100); led_set(false); delay_ms(100); iwdg_feed(); }
            delay_ms(700);
        } else {
            led_set(true);  delay_ms(250); iwdg_feed();
            led_set(false); delay_ms(250); iwdg_feed();
        }
        iwdg_feed();
    }
}
