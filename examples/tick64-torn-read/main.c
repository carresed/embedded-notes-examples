/*
 * Torn reads of a 64-bit tick counter shared with an ISR on Cortex-M4 (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-12-11-cortex-m-64-bit-tick-counter-torn-reads/
 *
 * SysTick fires every 200 cycles (80 kHz) and increments four counters: the article's plain
 * uint64_t, the same counter read with two 32-bit loads, and the hi/lo pair for the lock-free
 * fix. main() runs the article's boundary test on every reader: the counter is re-seeded a few
 * ticks below a 32-bit carry, the reader polls until it has crossed it, and any value that goes
 * backwards or jumps by more than 1000 ticks is counted as torn. 4000 carries per reader.
 *
 *   millis64_naive   article's "harmless" reader (volatile uint64_t; the compiler emits LDRD)
 *   millis64_split   what the compiler is allowed to emit: low word first, then high word
 *   millis64_crit    fix 1: PRIMASK critical section
 *   millis64_hilo    fix 2: hi-lo-hi retry (single writer ISR, reader below it)
 * Fix 3 (_Atomic uint64_t) is not built: the article advises against it and only gives a sketch.
 *
 * Board: Black Pill (STM32F401), 16 MHz HSI. LED on PC13:
 *   3 slow blinks, repeated  = both fixes saw zero torn reads
 *   steady on                = a fixed reader failed (should not happen)
 * With a debugger, look at `result` once the LED starts blinking: result.torn[] holds the
 * torn-read count per reader (order as in the list above). The split reader is expected to be
 * non-zero; the naive one depends on whether the core restarts an interrupted LDRD (check the
 * disassembly of millis64_naive: arm-none-eabi-objdump -d build/Debug/bin/tick64-torn-read.elf).
 */
#include <stdint.h>
#include <stdbool.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */

/* The symptom: plain volatile uint64_t written by SysTick_Handler, read from main. */
volatile uint64_t g_ticks_ms;            /* written by SysTick_Handler */

uint64_t millis64_naive(void)            /* article: millis64() */
{
    return g_ticks_ms;                   /* read from main context */
}

/* Fix 1: a short critical section (default choice). */
uint64_t millis64_crit(void)             /* article: millis64() */
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    uint64_t v = g_ticks_ms;
    __set_PRIMASK(primask);               /* restore, do not blindly enable */
    return v;
}

/* Fix 2: hi-lo-hi retry, one writer ISR, reader at lower priority. */
static volatile uint32_t g_tick_lo;
static volatile uint32_t g_tick_hi;

static void tick_hilo_update(void)        /* article: body of SysTick_Handler (fix 2) */
{
    uint32_t lo = g_tick_lo + 1U;
    g_tick_lo = lo;
    if (lo == 0U) {
        g_tick_hi = g_tick_hi + 1U;
    }
}

uint64_t millis64_hilo(void)              /* lower priority than the ISR */
{
    uint32_t hi1, lo, hi2;
    do {
        hi1 = g_tick_hi;
        lo  = g_tick_lo;
        hi2 = g_tick_hi;
    } while (hi1 != hi2);
    return ((uint64_t)hi1 << 32) | lo;
}

/* ---- Glue: the interleaving of the article's table, made explicit ---- */

/* Not in the article as code: the reader of the "failing interleaving" table (low word first,
 * then high word), which the compiler may legally produce at any optimisation level. */
__attribute__((noinline))
uint64_t millis64_split(void)
{
    const volatile uint32_t *w = (const volatile uint32_t *)&g_ticks_ms;   /* little endian */
    uint32_t lo = w[0];
    uint32_t hi = w[1];
    return ((uint64_t)hi << 32) | lo;
}

/* One tick source for all readers (the article's SysTick_Handler plus fix 2's). */
void SysTick_Handler(void)
{
    g_ticks_ms++;
    tick_hilo_update();
}

/* The article's torn_read_test(), parametrised by reader and seed. */
#define ROUNDS 4000u

static void seed(uint64_t v)              /* ISR cannot run while seeding */
{
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    g_ticks_ms = v;
    g_tick_hi = (uint32_t)(v >> 32);
    g_tick_lo = (uint32_t)v;
    __set_PRIMASK(pm);
}

static uint32_t torn_read_test(uint64_t (*reader)(void))
{
    uint32_t torn = 0;
    for (uint32_t r = 1; r <= ROUNDS; r++) {
        uint64_t base = (uint64_t)r << 32;
        seed(base | 0xFFFFFFF0u);          /* 16 ticks before the carry */
        for (volatile uint32_t j = r % 7u; j; j--) { }   /* vary the phase against SysTick */
        uint64_t prev = reader();
        for (uint32_t n = 0; n < 1000000u; n++) {
            uint64_t now = reader();
            if (now < prev || (now - prev) > 1000U) {
                torn++;                    /* breakpoint here */
            }
            prev = now;
            if (now > base + 0x100000020ULL) {
                break;                     /* crossed the boundary */
            }
        }
    }
    return torn;
}

/* ---- Result ---- */
struct test_result {
    uint32_t done;
    uint32_t torn[4];                      /* naive, split, crit, hilo */
};
volatile struct test_result result;

int main(void)
{
    led_init();
    led_blink(2, 100);                     /* start-up pause: the debugger can always connect */
    delay_ms(500);

    SystemCoreClockUpdate();
    SysTick_Config(200u - 1u);             /* 80 kHz at 16 MHz */

    result.torn[0] = torn_read_test(millis64_naive);
    result.torn[1] = torn_read_test(millis64_split);
    result.torn[2] = torn_read_test(millis64_crit);
    result.torn[3] = torn_read_test(millis64_hilo);
    result.done = 1;
    SysTick->CTRL = 0;

    if (result.torn[2] || result.torn[3]) {
        led_on();
        for (;;) { }
    }
    for (;;) {
        led_blink(3, 300);
        delay_ms(1000);
    }
}
