/*
 * RTC calendar, backup registers, tamper with timestamp and wake-up timer from Stop 2
 * (STM32L476, register level).
 * Article: https://blog.carrese.eu/articles/2026-06-20-stm32-rtc-backup-domain-tamper-wakeup/
 *
 * Board: Nucleo-L476RG, 4 MHz MSI (reset default). LD2 = PA5, B1 = PC13 = TAMP1 (low when pressed).
 * The RTC runs from the 32.768 kHz LSE crystal of the board; if the LSE does not start in about a
 * second the program falls back to the LSI (about 32 kHz, so the calendar is only approximate).
 *
 * What it does: on the first start (or after a tamper event, which erases the backup registers)
 * it sets the calendar and a magic value in BKP0R; on every later reset it only increments the
 * boot counter in BKP1R. Then it loops: store a sample in BKP2R..BKP4R, program the wake-up timer
 * for 10 s, enter Stop 2, and toggle LD2 in the wake-up interrupt. Pressing B1 raises a tamper
 * event: the timestamp is captured, the backup registers are erased, and the timestamp is
 * stored in tamper_time / tamper_date.
 *
 * To see the result: LD2 toggles every 10 s while the MCU is in Stop 2 (DBG_STOP is set in
 * DBGMCU so a debugger stays attached; this raises the Stop current). Watch cal_time, cal_date
 * (BCD, RTC_TR / RTC_DR format), boot_count, wake_count, tamper_time, tamper_date.
 *
 * The code between the markers is the article's, corrected (see the README); the pieces
 * wrapped in functions and the loop are glue. Fixes are marked FIX:, board changes BOARD:.
 */
#include <stdint.h>
#include "stm32l4xx.h"

#define MAGIC            0xDEADBEEFu
#define WAKEUP_SECONDS   10u

volatile uint32_t cal_time, cal_date;
volatile uint32_t boot_count, wake_count;
volatile uint32_t tamper_time, tamper_date, tamper_count;
static uint32_t rtc_use_lsi;      /* 1 when the LSE did not start */

static void led_init(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    (void)RCC->AHB2ENR;
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODE5) | GPIO_MODER_MODE5_0;   /* PA5 output */
}
static void led_toggle(void) { GPIOA->ODR ^= GPIO_ODR_OD5; }

/* ---- Code from the article ---- */
static void backup_domain_unlock(void)
{
    /* Step 1: Enable the PWR clock and backup domain write access */
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;   /* FIX: APB1ENR1 on L4 (was RCC->APB1ENR / RCC_APB1ENR_PWREN) */
    (void)RCC->APB1ENR1;
    PWR->CR1 |= PWR_CR1_DBP;               /* enable backup domain write access */
    /* Wait for DBP to be set (usually immediate, but check) */
    while (!(PWR->CR1 & PWR_CR1_DBP));
}

static void rtc_clock_init(void)
{
    /* Step 2: Enable the LSE, select it as RTC clock source, enable the RTC clock */
    RCC->BDCR |= RCC_BDCR_LSEON;           /* FIX: the LSE must be started and ready (was missing) */
    for (uint32_t t = 0; t < 2000000u && !(RCC->BDCR & RCC_BDCR_LSERDY); t++) { }
    if (RCC->BDCR & RCC_BDCR_LSERDY) {
        RCC->BDCR |= RCC_BDCR_RTCSEL_0;    /* FIX: RTCSEL = 01 is LSE (was |= RCC_BDCR_RTCSEL, i.e. 11 = HSE/32) */
    } else {
        /* BOARD: LSE not running: fall back to the LSI (RTCSEL = 10) */
        RCC->BDCR &= ~RCC_BDCR_LSEON;
        RCC->CSR |= RCC_CSR_LSION;
        while (!(RCC->CSR & RCC_CSR_LSIRDY)) { }
        RCC->BDCR |= RCC_BDCR_RTCSEL_1;
        rtc_use_lsi = 1;
    }
    RCC->BDCR |= RCC_BDCR_RTCEN;           /* enable RTC clock */
}

static void init_rtc_calendar(void)
{
    /* FIX: RTC registers are write protected: unlock with the two keys (was missing) */
    RTC->WPR = 0xCA;
    RTC->WPR = 0x53;

    /* Enter init mode */
    RTC->ISR |= RTC_ISR_INIT;              /* request init mode */
    while (!(RTC->ISR & RTC_ISR_INITF));   /* wait until RTC acknowledges init mode */

    /* Configure prescaler (LSE = 32768 Hz) */
    if (!rtc_use_lsi) {
        RTC->PRER = (0x7F << 16)           /* async prescaler = 128 -> 256 Hz */
                  | (0xFF << 0);           /* sync prescaler = 256 -> 1 Hz */
    } else {
        RTC->PRER = (0x7F << 16) | 249;    /* BOARD: LSI ~32 kHz: 32000 / (128 * 250) = 1 Hz */
    }

    /* Set initial time: 14:30:00 */
    RTC->TR = (0 << RTC_TR_PM_Pos)         /* AM/PM, active if FMT=12h */
            | (1 << RTC_TR_HT_Pos)         /* FIX: hours tens = 1 (was 0x14 << HT_Pos) */
            | (4 << RTC_TR_HU_Pos)         /* hours units = 4 (so 14) */
            | (3 << RTC_TR_MNT_Pos)        /* minutes tens = 3 */
            | (0 << RTC_TR_MNU_Pos)        /* minutes units = 0 */
            | (0 << RTC_TR_ST_Pos)         /* seconds tens = 0 */
            | (0 << RTC_TR_SU_Pos);        /* seconds units = 0 */

    /* Set initial date: 2026-06-20 (a Saturday) */
    RTC->DR = (2 << RTC_DR_YT_Pos)         /* FIX: year tens = 2 (was 0) */
            | (6 << RTC_DR_YU_Pos)         /* year units = 6 -> 2026 */
            | (6 << RTC_DR_WDU_Pos)        /* FIX: weekday 6 = Saturday (was 0, which is not valid; 1 = Monday) */
            | (6 << RTC_DR_MU_Pos)         /* month units = 6 -> June */
            | (2 << RTC_DR_DT_Pos)         /* date tens = 2 */
            | (0 << RTC_DR_DU_Pos);        /* date units = 0 -> 20th */

    /* Format is 24-hour by default */
    RTC->CR &= ~RTC_CR_FMT;                /* 24-hour format */

    /* Exit init mode */
    RTC->ISR &= ~RTC_ISR_INIT;             /* leave init mode */

    /* Wait for register synchronisation (~2 RTCCLK cycles) */
    RTC->ISR &= ~RTC_ISR_RSF;              /* clear the sync flag */
    while (!(RTC->ISR & RTC_ISR_RSF));     /* wait for shadow registers to sync */
}

static void tamper_init(void)
{
    /* Configure TAMP1 on PC13 */
    RTC->TAMPCR |= RTC_TAMPCR_TAMP1E;      /* enable tamper 1 */
    RTC->TAMPCR |= RTC_TAMPCR_TAMP1TRG;    /* active edge: falling (high -> low) */
    RTC->TAMPCR |= RTC_TAMPCR_TAMPIE;      /* interrupt enable */
    RTC->TAMPCR |= RTC_TAMPCR_TAMPTS;      /* FIX: timestamp on tamper event (was RTC_TAMPCR_TSIE, which does not exist) */

    /* Optional: validate with 2 RTC clock samples (debounce) */
    RTC->TAMPCR |= RTC_TAMPCR_TAMPFLT_0;   /* 2 consecutive samples */
    RTC->TAMPCR |= RTC_TAMPCR_TAMP1IE;     /* BOARD: individual interrupt enable, needed with the filter; harmless otherwise */

    /* Enable timestamp */
    RTC->CR |= RTC_CR_TSE;                 /* timestamp enable */
    RTC->CR |= RTC_CR_TSIE;                /* timestamp interrupt */

    /* FIX: tamper and timestamp events reach the CPU through EXTI line 19 (rising edge) */
    EXTI->IMR1  |= EXTI_IMR1_IM19;
    EXTI->RTSR1 |= EXTI_RTSR1_RT19;
    NVIC_EnableIRQ(TAMP_STAMP_IRQn);
}

/* In the RTC interrupt handler: */
void TAMP_STAMP_IRQHandler(void)           /* FIX: this is the vector name on L4 (was RTC_IRQHandler) */
{
    if (RTC->ISR & RTC_ISR_TAMP1F) {
        tamper_time = RTC->TSTR;           /* read timestamp hours/min/sec */
        tamper_date = RTC->TSDR;           /* read timestamp date */
        tamper_count++;
        RTC->ISR &= ~RTC_ISR_TAMP1F;       /* clear flag */
    }
    if (RTC->ISR & RTC_ISR_TSF) {
        RTC->ISR &= ~RTC_ISR_TSF;          /* clear timestamp flag */
    }
    EXTI->PR1 = EXTI_PR1_PIF19;            /* FIX: clear the EXTI line too */
}

static void wakeup_program(uint32_t seconds)
{
    /* Configure the wake-up timer for an interval of 'seconds' seconds.
     * WUCKSEL = 10x -> CK_SPRE (1 Hz, the sync prescaler output)
     * Wake-up time = (WUT + 1) * 1 second */
    RTC->WPR = 0xCA;                       /* FIX: unlock (needed, and no init mode: WUTR is written with WUTE = 0 and WUTWF = 1) */
    RTC->WPR = 0x53;
    RTC->CR &= ~RTC_CR_WUTE;
    while (!(RTC->ISR & RTC_ISR_WUTWF));

    RTC->WUTR = seconds - 1;               /* FIX: wake-up auto-reload value (was 9999 for "10 seconds") */
    RTC->CR = (RTC->CR & ~RTC_CR_WUCKSEL_Msk) /* clear WUCKSEL field */
            | RTC_CR_WUCKSEL_2             /* FIX: CK_SPRE = 1 Hz is WUCKSEL = 100 (was 3 = RTCCLK/2) */
            | RTC_CR_WUTE;                 /* enable wake-up timer */

    RTC->CR |= RTC_CR_WUTIE;               /* enable wake-up interrupt */
    RTC->ISR &= ~RTC_ISR_WUTF;
    RTC->WPR = 0xFF;                       /* lock again */

    /* FIX: the wake-up timer interrupt goes through EXTI line 20 (rising edge) */
    EXTI->IMR1  |= EXTI_IMR1_IM20;
    EXTI->RTSR1 |= EXTI_RTSR1_RT20;
    NVIC_EnableIRQ(RTC_WKUP_IRQn);
}

static void enter_stop2(void)
{
    /* Now enter STOP 2 mode on the main CPU */
    PWR->CR1 = (PWR->CR1 & ~PWR_CR1_LPMS) | PWR_CR1_LPMS_STOP2;   /* FIX: L4 selects the mode with LPMS (was LPDS/PDDS, which do not exist on L4) */
    SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;     /* select deepsleep */
    __WFI();                               /* enter STOP 2 */
    SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
}

void RTC_WKUP_IRQHandler(void)
{
    if (RTC->ISR & RTC_ISR_WUTF) {
        RTC->ISR &= ~RTC_ISR_WUTF;         /* clear wake-up flag */
        EXTI->PR1 = EXTI_PR1_PIF20;        /* FIX: clear EXTI line 20 (EXTI_PR1_PR20 does not exist) */
        wake_count++;
        led_toggle();
    }
}
/* ---- End of the article's code ---- */

int main(void)
{
    led_init();
    DBGMCU->CR |= DBGMCU_CR_DBG_STOP;      /* keep the debugger attached in Stop mode */

    backup_domain_unlock();

    /* Backup registers: persisting state across resets */
    if (RTC->BKP0R != MAGIC) {
        /* First boot after complete power loss (or reset of the backup domain, or a tamper event) */
        RCC->BDCR |= RCC_BDCR_BDRST;       /* BOARD: start from a known state; the RTC clock source can only be set once */
        RCC->BDCR &= ~RCC_BDCR_BDRST;
        rtc_clock_init();
        init_rtc_calendar();               /* set date/time (here: fixed value; a real product gets it from outside) */
        RTC->BKP0R = MAGIC;                /* mark as initialised */
        RTC->BKP1R = 1;                    /* count of boots since the backup domain was set up */
        boot_count = 1;
    } else {
        /* RTC is running from VBAT / LSE: no need to reinitialise */
        boot_count = ++RTC->BKP1R;
    }
    tamper_init();

    for (;;) {
        cal_time = RTC->TR;
        cal_date = RTC->DR;

        /* Store a time-stamped event before shutdown */
        RTC->BKP2R = wake_count;           /* event code */
        RTC->BKP3R = RTC->TR;              /* capture current time */
        RTC->BKP4R = RTC->DR;              /* capture current date */

        wakeup_program(WAKEUP_SECONDS);
        enter_stop2();
    }
}
