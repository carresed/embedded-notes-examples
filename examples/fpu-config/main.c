/*
 * FPU on the Cortex-M4F at register level: CPACR, NOCP fault, lazy stacking, FPSCR (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-18-stm32-fpu-configuration-register-level/
 *
 * Self-test, no extra hardware:
 *   1. CPACR after SystemInit has CP10/CP11 = 0b11 (bits 23:20).
 *   2. The FPU is switched off again, a float instruction is executed on purpose and the UsageFault
 *      handler checks UFSR.NOCP, re-enables the FPU with the article's sequence and returns: the
 *      instruction is retried and succeeds. A reset always recovers the board.
 *   3. A float calculation (the article's practical example).
 *   4. A SysTick ISR that uses floats runs while main() accumulates floats: the result of main()
 *      must be exact, with lazy stacking on (reset default) and with it off (FPU->FPCCR LSPEN = 0).
 *   5. FPSCR.FZ: a subnormal operand is flushed to zero only when FZ is set.
 *
 * Board: WeAct Black Pill STM32F401, 16 MHz HSI, built with -mfloat-abi=hard (see CMakeLists.txt).
 * LED PC13 (active low): on = every check passed, fast blinking = a check failed. Details in the
 * variables `fail_mask`, `cpacr`, `fpccr`, `fpdscr`, `fpscr_in_isr` (debugger).
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */
static void fpu_enable(void)
{
    /* Enable FPU: CP10=11, CP11=11 */
    /* FIX: CP10 is CPACR[21:20] and CP11 is CPACR[23:22]; the article shifted by 10 and 11 */
    SCB->CPACR |= (3UL << 20) | (3UL << 22);
    __DSB();
    __ISB();
}

static void lazy_stacking_off(void)
{
    /* FIX: CMSIS names the FPU registers FPU->FPCCR (the article had FPCCR->FPCCR) */
    FPU->FPCCR &= ~(1UL << 30);  /* Disable lazy stacking */
}

static void flush_to_zero_and_default_nan(void)
{
    /* FIX: FPSCR is not a variable or a memory-mapped register; use the CMSIS accessors */
    __set_FPSCR(__get_FPSCR() | (1UL << 24));   /* FZ = 1 */
    __set_FPSCR(__get_FPSCR() | (1UL << 25));   /* DN = 1 */
}
/* ---- End of the article's code ---- */

volatile uint32_t fail_mask, cpacr, fpccr, fpdscr, fpscr_in_isr, nocp_seen;

/* Step 2: UsageFault handler. NOCP is a precise fault, so returning retries the instruction. */
void UsageFault_Handler(void)
{
    if (SCB->CFSR & SCB_CFSR_NOCP_Msk) {
        nocp_seen = 1;
        SCB->CFSR = SCB_CFSR_NOCP_Msk;      /* write 1 to clear */
        fpu_enable();
    } else {
        NVIC_SystemReset();                 /* anything else: reset, nothing is left half-configured */
    }
}

static void __attribute__((noinline)) float_instruction_with_fpu_off(void)
{
    /* No FP context is live here: clear CONTROL.FPCA so that the exception entry does not stack FP state. */
    __set_CONTROL(__get_CONTROL() & ~CONTROL_FPCA_Msk);
    __ISB();
    SCB->CPACR &= ~((3UL << 20) | (3UL << 22));
    __DSB();
    __ISB();
    /* The first FP instruction faults with NOCP; after the handler re-enabled the FPU it executes. */
    __asm volatile ("vmov s0, %0" : : "r" (0x40490fdbu) : "s0");   /* 3.14159274f */
}

/* Step 4: floats in an ISR while main() uses the FPU. */
static volatile float isr_value = 1.0f;
void SysTick_Handler(void)
{
    isr_value = isr_value * 1.0001f + 0.25f;
    fpscr_in_isr = __get_FPSCR();
}

static int __attribute__((noinline)) isr_vs_main(void)
{
    float acc = 0.0f;
    for (uint32_t i = 0; i < 400000; i++) {
        acc += 0.5f;                        /* exact in single precision up to 2^24 */
        __asm volatile ("" : "+t" (acc));   /* keep acc in an FPU register across the loop */
    }
    return acc == 200000.0f;
}

/* Step 5 */
static int __attribute__((noinline)) subnormal_is_flushed(void)
{
    volatile float tiny = 1.0e-40f;         /* subnormal */
    volatile float r = tiny * 1.0f;
    return r == 0.0f;
}

int main(void)
{
    led_init();

    /* 1. SystemInit (CMSIS template) already enabled the FPU: __FPU_USED is 1 with -mfloat-abi=hard. */
    cpacr = SCB->CPACR;
    if (((cpacr >> 20) & 0xF) != 0xF) { fail_mask |= 1u << 0; }
    fpccr = FPU->FPCCR;
    if (!(fpccr & FPU_FPCCR_LSPEN_Msk)) { fail_mask |= 1u << 1; }   /* reset default: lazy stacking on */
    fpdscr = FPU->FPDSCR;                                  /* at 0xE000EF3C; the article listed FPSCR here */

    /* 2. NOCP on purpose. */
    SCB->SHCSR |= SCB_SHCSR_USGFAULTENA_Msk;
    float_instruction_with_fpu_off();
    if (!nocp_seen || ((SCB->CPACR >> 20) & 0xF) != 0xF) { fail_mask |= 1u << 2; }

    /* 3. The article's practical example: a float multiply. */
    volatile float a = 3.14159f;
    volatile float b = 2.71828f;
    volatile float c = a * b;
    if (!(c > 8.539f && c < 8.540f)) { fail_mask |= 1u << 3; }

    /* 4. ISR using the FPU, lazy stacking on, then off. */
    SysTick->LOAD = 16000 - 1;               /* 1 ms at 16 MHz */
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
    if (!isr_vs_main()) { fail_mask |= 1u << 4; }
    lazy_stacking_off();
    if (!isr_vs_main()) { fail_mask |= 1u << 5; }
    SysTick->CTRL = 0;

    /* 5. FZ. */
    if (subnormal_is_flushed()) { fail_mask |= 1u << 6; }   /* not flushed by default */
    flush_to_zero_and_default_nan();
    if (!subnormal_is_flushed()) { fail_mask |= 1u << 7; }

    if (fail_mask == 0) {
        led_on();
        for (;;) { }
    }
    for (;;) { led_blink(1, 100); }
}
