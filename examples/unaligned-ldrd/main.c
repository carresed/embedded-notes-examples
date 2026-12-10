/*
 * Unaligned access fault on Cortex-M4: casting a byte buffer to uint64_t* (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-12-04-cortex-m-unaligned-access-ldrd-packed-struct-fault/
 *
 * A "wire" buffer holds a 64-bit field at an odd offset. read_u64_safe() (memcpy) works on any
 * address. read_u64_cast() (pointer cast, undefined behaviour) makes the compiler emit LDRD,
 * which faults on an unaligned address even with SCB->CCR.UNALIGN_TRP clear: the UsageFault
 * handler sees CFSR.UNALIGNED and records the faulting PC.
 *
 * Board: Black Pill (STM32F401), 16 MHz HSI. LED on PC13:
 *   3 slow blinks  = safe read returned the right value
 *   fast blinking  = UsageFault with CFSR.UNALIGNED (expected after the cast read)
 *   steady on      = anything else (wrong value, other fault)
 * With a debugger, look at `fault_log` (in .noinit, survives a reset).
 */
#include <stdint.h>
#include <string.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */
#define CFSR_UNALIGNED  (1UL << 24)   /* UFSR.UNALIGNED = CFSR bit 24 */

/* Undefined behaviour if p is not 8-byte aligned. */
__attribute__((noinline))
uint64_t read_u64_cast(const uint8_t *p)
{
    return *(const uint64_t *)p;
}

static inline uint64_t load_u64(const void *p)
{
    uint64_t v;
    memcpy(&v, p, sizeof v);   /* host byte order */
    return v;
}

/* ---- Fault recording ---- */
struct fault_log {
    uint32_t magic;
    uint32_t cfsr;
    uint32_t pc;               /* stacked PC: the faulting instruction */
};
__attribute__((section(".noinit"))) volatile struct fault_log fault_log;

void fault_report(const uint32_t *frame)   /* frame = stacked r0-r3,r12,lr,pc,xpsr */
{
    uint32_t cfsr = SCB->CFSR;
    fault_log.cfsr = cfsr;
    fault_log.pc = frame[6];
    fault_log.magic = 0xFA017ED0u;

    if (cfsr & CFSR_UNALIGNED) {
        for (;;) { led_blink(1, 80); }
    }
    led_on();
    for (;;) { }
}

/* Pass the right stack pointer (MSP or PSP) to fault_report(). */
__attribute__((naked)) void UsageFault_Handler(void)
{
    __asm volatile(
        "tst lr, #4      \n"
        "ite eq          \n"
        "mrseq r0, msp   \n"
        "mrsne r0, psp   \n"
        "b fault_report  \n");
}
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile(
        "tst lr, #4      \n"
        "ite eq          \n"
        "mrseq r0, msp   \n"
        "mrsne r0, psp   \n"
        "b fault_report  \n");
}

/* ---- Demo ---- */
/* 4-byte aligned array; the 64-bit field sits at offset 3 (as in a packed wire format). */
static uint32_t wire_words[4];

int main(void)
{
    led_init();
    SCB->SHCSR |= SCB_SHCSR_USGFAULTENA_Msk;     /* UsageFault instead of HardFault */

    uint8_t *wire = (uint8_t *)wire_words;
    const uint64_t expected = 0x1122334455667788ull;
    memcpy(&wire[3], &expected, sizeof expected);

    /* 1. Safe: memcpy works at any address */
    if (load_u64(&wire[3]) != expected) {
        led_on();
        for (;;) { }
    }
    led_blink(3, 400);
    delay_ms(600);

    /* 2. Cast: LDRD on an odd address -> UsageFault (UNALIGNED) */
    volatile uint64_t v = read_u64_cast(&wire[3]);
    (void)v;

    led_on();                                    /* not reached on Cortex-M3/M4/M7 */
    for (;;) { }
}
