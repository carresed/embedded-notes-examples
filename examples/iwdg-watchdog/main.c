/*
 * IWDG watchdog with reset-cause detection (STM32F401, WeAct Black Pill).
 * Article: https://blog.carrese.eu/articles/2026-06-15-stm32-iwdg-watchdog-production/
 *
 * The article's IWDG_Init()/IWDG_Feed() (3 s timeout), the DBGMCU freeze and store_reset_cause().
 * The demo hangs ONCE on purpose to show a watchdog reset, then keeps running normally:
 *
 *   - Power-on / NRST / reflash: LED blinks once (slow), then "work" for ~2.5 s (LED toggles every
 *     500 ms, IWDG fed after every step), then the firmware hangs in a busy loop.
 *   - ~3 s later the IWDG resets the MCU. The new boot sees IWDGRSTF: LED blinks 3 times (fast)
 *     and from then on the firmware never hangs again, so there is no reset loop.
 *   - Another NRST press or power cycle repeats the sequence.
 *
 * Recoverability: the IWDG is frozen while the debugger halts the core (DBGMCU), the timeout is
 * 3 s, and the hang happens only after a non-watchdog reset. Even in the hang phase SWD works
 * (connect under reset if needed).
 *
 * Variables to watch with a debugger: reset_cause (1 = IWDG, 2 = WWDG, 3 = software, 4 = NRST pin,
 * 5 = power-on), RTC->BKP0R (same value, kept in the backup domain), iwdg_reset_seen.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

/* BOARD: the CMSIS header already defines these; the article defines its own copies. */
#undef IWDG_SR_PVU
#undef IWDG_SR_RVU

/* ---- Code from the article ---- */
/* Desired timeout ≈ 3.0 s @ 40 kHz LSI typical */
#define IWDG_PRESCALER   4    /* PR=4 → /64 */
#define IWDG_RLR         1875 /* (1875+1)*64/40000 ≈ 3.0 s */

/* Status register busy flags */
#define IWDG_SR_PVU      (1U << 0)
#define IWDG_SR_RVU      (1U << 1)

static void iwdg_write_enable(void)
{
    IWDG->KR = 0x5555;   /* Enable write access to PR and RLR */
}

static void iwdg_write_disable(void)
{
    IWDG->KR = 0x0000;   /* Disable write access */
}

static void iwdg_wait_for_update(void)
{
    /* Poll until both PVU and RVU are cleared */
    while (IWDG->SR & (IWDG_SR_PVU | IWDG_SR_RVU)) { }
}

void IWDG_Init(void)
{
    /* Step 1: Enable write access to PR and RLR */
    iwdg_write_enable();

    /* Step 2: Set prescaler to /64 */
    IWDG->PR = IWDG_PRESCALER;
    iwdg_wait_for_update();   /* Wait for PVU to clear */

    /* Step 3: Set reload value */
    IWDG->RLR = IWDG_RLR;
    iwdg_wait_for_update();   /* Wait for RVU to clear */

    /* Step 4: Start the watchdog by writing the key */
    IWDG->KR = 0xCCCC;

    /* Step 5: Disable write access */
    iwdg_write_disable();
}

void IWDG_Feed(void)
{
    /* Write the reload key — reloads RLR into the counter */
    IWDG->KR = 0xAAAA;
}

/* Store reset cause in RTC backup register for post-mortem analysis */
void store_reset_cause(void)
{
    uint32_t rcc_csr = RCC->CSR;
    uint32_t cause = 0;

    if (rcc_csr & RCC_CSR_IWDGRSTF)    cause = 1;
    else if (rcc_csr & RCC_CSR_WWDGRSTF) cause = 2;
    else if (rcc_csr & RCC_CSR_SFTRSTF) cause = 3;  /* Software reset */
    else if (rcc_csr & RCC_CSR_PINRSTF) cause = 4;  /* NRST pin */
    else if (rcc_csr & RCC_CSR_PORRSTF) cause = 5;  /* Power-on reset */

    if (cause) {
        /* Enable backup domain write */
        RCC->APB1ENR |= RCC_APB1ENR_PWREN;   /* FIX: PWR clock must be on to write PWR->CR */
        PWR->CR |= PWR_CR_DBP;
        RTC->BKP0R = (RTC->BKP0R & 0xFF00) | cause;
        PWR->CR &= ~PWR_CR_DBP;
    }

    /* Clear the reset flags */
#if defined(STM32F4)
    RCC->CSR |= RCC_CSR_RMVF;
#endif
}
/* ---- End of the article's code ---- */

volatile uint32_t reset_cause;       /* decoded like store_reset_cause() */
volatile uint32_t iwdg_reset_seen;

int main(void)
{
    led_init();

    /* Article, "Debug Mode": freeze the IWDG while the core is halted by the debugger. */
    DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP;

    /* Read the cause before store_reset_cause() clears the flags. */
    iwdg_reset_seen = (RCC->CSR & RCC_CSR_IWDGRSTF) ? 1u : 0u;
    store_reset_cause();
    reset_cause = RTC->BKP0R & 0xFFu;   /* value just stored by the article's function */

    if (iwdg_reset_seen) led_blink(3, 100);
    else                 led_blink(1, 400);

    IWDG_Init();                         /* ~3 s timeout */

    for (uint32_t step = 0;; step++) {
        /* "work", then a checkpoint feed */
        led_on();  delay_ms(250);
        led_off(); delay_ms(250);
        IWDG_Feed();

        /* Simulated fault: after 5 healthy steps, hang once (never after a watchdog reset). */
        if (!iwdg_reset_seen && step == 4) {
            for (;;) { }                 /* the IWDG resets the MCU ~3 s later */
        }
    }
}
