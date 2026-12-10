/*
 * MPU regions with a deliberate, recoverable violation (STM32F401, Cortex-M4 MPU with 8 regions).
 * Article: https://blog.carrese.eu/articles/2026-06-23-stm32-mpu-memory-protection-configuration/
 *
 * MPU_Init_Production() is the article's code (with the RASR encoding as corrected on 2026-12-10).
 * Three violations are then raised on purpose from unprivileged thread code and must be caught
 * by MemManage_Handler:
 *   1. write to a variable in the "privileged only" SRAM region      -> DACCVIOL, MMFAR = address
 *   2. write to a peripheral register (peripheral region is priv-only) -> DACCVIOL, MMFAR = address
 *   3. execute code copied to the XN task region                      -> IACCVIOL
 *
 * Fault-safe by design (BOARD/glue, not in the article): the handler is privileged, clears the
 * fault status, forces the stacked PC to a recovery function and clears CONTROL.nPRIV, so the
 * program continues at privilege level 0 instead of looping in the handler. Nothing here spins
 * with interrupts masked or sleeps: the debugger can halt at any time and NRST always resets.
 * An unexpected fault (wrong address/flag) or a HardFault blinks fast and then resets the chip.
 *
 * Board: WeAct Black Pill STM32F401, 16 MHz HSI. LED PC13 (active low): slow blink (500 ms) =
 * all three violations were caught as expected; fast blink (60 ms) = something unexpected.
 * In the debugger: `results` counts the caught violations (3 when done), `last_cfsr/last_mmfar`
 * hold the last fault status.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */
#define MPU_REGION_FLASH     0
#define MPU_REGION_SRAM_DATA 1
#define MPU_REGION_SRAM_RTOS 2
#define MPU_REGION_SRAM_TASK 3
#define MPU_REGION_PERIPH    4

void MPU_Init_Production(void) {
    /* Disable during config */
    MPU->CTRL = 0;
    __DSB(); __ISB();

    /* Region 0: Flash (512 KB) — privileged RO, unprivileged RO, XN cleared */
    MPU->RNR  = MPU_REGION_FLASH;
    MPU->RBAR = 0x08000000 | MPU_RBAR_VALID_Msk | (MPU_REGION_FLASH << MPU_RBAR_REGION_Pos);
    MPU->RASR = (18 << 1)              /* SIZE: log2(512KB)-1 = 18 */
              | (0x06 << MPU_RASR_AP_Pos)             /* AP: RO/RO */
              | (1 << MPU_RASR_C_Pos)   /* TEX=0, C=1, B=0 (Write-Through) */
              | (1 << MPU_RASR_ENABLE_Pos);

    /* Region 1: .data + .bss (32 KB) — privileged RW, unprivileged no access */
    MPU->RNR  = MPU_REGION_SRAM_DATA;
    MPU->RBAR = 0x20000000 | MPU_RBAR_VALID_Msk | (MPU_REGION_SRAM_DATA << MPU_RBAR_REGION_Pos);
    MPU->RASR = (14 << 1)              /* SIZE: log2(32KB)-1 = 14 */
              | (0x01 << MPU_RASR_AP_Pos)             /* AP: privileged RW, unprivileged no access */
              | (1 << MPU_RASR_TEX_Pos) /* TEX=1, C=1, B=1, S=1 (WBWA) */
              | (1 << MPU_RASR_C_Pos)
              | (1 << MPU_RASR_B_Pos)
              | (1 << MPU_RASR_S_Pos)
              | (1 << MPU_RASR_ENABLE_Pos);

    /* Region 2: RTOS kernel structures (16 KB) — privileged RW only */
    MPU->RNR  = MPU_REGION_SRAM_RTOS;
    MPU->RBAR = 0x20008000 | MPU_RBAR_VALID_Msk | (MPU_REGION_SRAM_RTOS << MPU_RBAR_REGION_Pos);
    MPU->RASR = (13 << 1)              /* SIZE: log2(16KB)-1 = 13 */
              | (0x01 << MPU_RASR_AP_Pos)             /* AP: privileged RW only */
              | (1 << MPU_RASR_TEX_Pos)
              | (1 << MPU_RASR_C_Pos)
              | (1 << MPU_RASR_B_Pos)
              | (1 << MPU_RASR_S_Pos)
              | (1 << MPU_RASR_ENABLE_Pos);

    /* Region 3: Task stacks (8 KB) — unprivileged RW, XN enabled */
    MPU->RNR  = MPU_REGION_SRAM_TASK;
    MPU->RBAR = 0x2000C000 | MPU_RBAR_VALID_Msk | (MPU_REGION_SRAM_TASK << MPU_RBAR_REGION_Pos);
    MPU->RASR = (12 << 1)              /* SIZE: log2(8KB)-1 = 12 */
              | (0x03 << MPU_RASR_AP_Pos)             /* AP: RW/RW */
              | (1 << MPU_RASR_TEX_Pos)
              | (1 << MPU_RASR_C_Pos)
              | (1 << MPU_RASR_B_Pos)
              | (1 << MPU_RASR_S_Pos)
              | (1 << MPU_RASR_ENABLE_Pos)
              | MPU_RASR_XN_Msk;           /* XN — no code execution from stack */

    /* Region 4: Peripherals (0x40000000–0x5FFFFFFF) — privileged RW, Device, XN */
    MPU->RNR  = MPU_REGION_PERIPH;
    MPU->RBAR = 0x40000000 | MPU_RBAR_VALID_Msk | (MPU_REGION_PERIPH << MPU_RBAR_REGION_Pos);
    MPU->RASR = (28 << 1)              /* SIZE: log2(512MB)-1 = 28 */
              | (0x01 << MPU_RASR_AP_Pos)             /* AP: privileged RW only */
              | (0 << MPU_RASR_TEX_Pos)
              | (1 << MPU_RASR_B_Pos)  /* Device: TEX=0, C=0, B=1 */
              | (1 << MPU_RASR_S_Pos)  /* Shareable */
              | (1 << MPU_RASR_ENABLE_Pos)
              | MPU_RASR_XN_Msk;           /* XN */

    /* Enable MPU with privileged background region */
    MPU->CTRL = MPU_CTRL_ENABLE_Msk | MPU_CTRL_PRIVDEFENA_Msk;
    __DSB(); __ISB();
}
/* ---- End of the article's code ---- */

/* ---- Glue: deliberate violations and the MemManage handler (not in the article) ---- */
#define TASK_REGION_BASE 0x2000C000u
#define TASK_STACK_TOP   0x2000E000u    /* PSP start, end of region 3 */
#define CODE_IN_STACK    (TASK_REGION_BASE + 0x1000u)

typedef struct {
    void (*fn)(void);       /* runs unprivileged */
    uint32_t cfsr_flag;     /* expected MMFSR bit: DACCVIOL (1<<1) or IACCVIOL (1<<0) */
    uint32_t addr;          /* expected MMFAR (data) or stacked PC (instruction) */
} test_t;

static volatile uint32_t protected_var = 0x600DF00Du;   /* lives in region 1 (privileged only) */

static void test_write_sram(void)   { *(volatile uint32_t *)&protected_var = 0xBAD; }
static void test_write_periph(void) { GPIOC->BSRR = GPIO_BSRR_BR13; }
static void test_exec_stack(void)
{
    volatile uint16_t *code = (volatile uint16_t *)CODE_IN_STACK;
    code[0] = 0x4770;                            /* bx lr */
    __DSB(); __ISB();
    ((void (*)(void))(CODE_IN_STACK | 1u))();    /* XN: must fault */
}

static test_t tests[3];
static volatile uint32_t results, next_test, last_cfsr, last_mmfar, failed;

static void fail_forever(void)
{
    for (;;) { led_on(); delay_ms(60); led_off(); delay_ms(60); }   /* the debugger/NRST still work */
}

/* Switch to unprivileged thread mode on PSP (inside the task region) and call fn. Never returns:
   after the fault, memmanage_c() redirects execution to recovery(). */
__attribute__((naked)) static void run_unpriv(__attribute__((unused)) void (*fn)(void))
{
    __asm volatile(
        " ldr  r1, =%0      \n"
        " msr  psp, r1      \n"
        " movs r2, #3       \n"      /* CONTROL: SPSEL=1 (PSP), nPRIV=1 (unprivileged) */
        " msr  control, r2  \n"
        " isb               \n"
        " bx   r0           \n"
        :: "i"(TASK_STACK_TOP) : "r1", "r2");
}

/* Runs privileged (nPRIV cleared by the handler) after each caught violation. */
static void recovery(void)
{
    if (failed) fail_forever();
    if (next_test < 3) run_unpriv(tests[next_test].fn);
    if (results == 3 && protected_var == 0x600DF00Du) {   /* the writes never reached SRAM */
        for (;;) { led_on(); delay_ms(500); led_off(); delay_ms(500); }
    }
    fail_forever();
}

void memmanage_c(uint32_t *frame)
{
    uint32_t cfsr = SCB->CFSR;
    uint32_t mmfsr = cfsr & 0xFFu;
    const test_t *t = &tests[next_test < 3 ? next_test : 2];
    last_cfsr = cfsr;
    last_mmfar = SCB->MMFAR;

    int ok = (next_test < 3) && (mmfsr & t->cfsr_flag);
    if (ok && (t->cfsr_flag & (1u << 1)))                /* data: address must match */
        ok = (mmfsr & (1u << 7)) && last_mmfar == t->addr;
    if (ok && (t->cfsr_flag & 1u))                       /* instruction: stacked PC must match */
        ok = (frame[6] & ~1u) == t->addr;
    if (ok) results++; else failed = 1;
    next_test++;

    SCB->CFSR = mmfsr;                  /* MMFSR bits are write-one-to-clear */
    frame[6] = (uint32_t)recovery;      /* return to recovery() instead of the faulting instruction */
    frame[7] |= 1u << 24;               /* keep the Thumb bit set in the stacked xPSR */
    __set_CONTROL(__get_CONTROL() & ~1u); /* nPRIV = 0: recovery() runs privileged */
    __ISB();
}

__attribute__((naked)) void MemManage_Handler(void)
{
    __asm volatile(
        " tst   lr, #4      \n"      /* EXC_RETURN bit 2: stack in use before the fault */
        " ite   eq          \n"
        " mrseq r0, msp     \n"
        " mrsne r0, psp     \n"
        " b     memmanage_c \n");
}

void HardFault_Handler(void)    /* not expected; do not hang: blink, then reset */
{
    for (int i = 0; i < 10; i++) { led_on(); delay_ms(60); led_off(); delay_ms(60); }
    NVIC_SystemReset();
}

int main(void)
{
    led_init();
    tests[0] = (test_t){ test_write_sram,   1u << 1, (uint32_t)&protected_var };
    tests[1] = (test_t){ test_write_periph, 1u << 1, (uint32_t)&GPIOC->BSRR };
    tests[2] = (test_t){ test_exec_stack,   1u << 0, CODE_IN_STACK };

    if (((MPU->TYPE & MPU_TYPE_DREGION_Msk) >> MPU_TYPE_DREGION_Pos) < 5 ||
        (uint32_t)&protected_var >= 0x20008000u)
        fail_forever();                     /* this part has no (enough) MPU regions */

    SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk;    /* otherwise MemManage escalates to HardFault */
    MPU_Init_Production();

    run_unpriv(tests[0].fn);
    return 0;                               /* not reached */
}
