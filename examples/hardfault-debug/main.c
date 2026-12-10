/*
 * HardFault capture on the Cortex-M4: naked handler, stacked frame, CFSR/HFSR/BFAR (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-22-stm32-hardfault-debug-register-level/
 *
 * The article's HardFault_Handler and hard_fault_capture() are used as they are (printf() is
 * redirected to a polled USART2 transmitter below). Nothing faults unless you ask for it: FAULT_TEST
 * (CMakeLists.txt, default 0) selects one fault raised on purpose after the start-up message:
 *   0 none   1 bus fault (read from a reserved address)   2 divide by zero   3 unaligned word
 *   access   4 undefined instruction
 * After the dump the handler spins; a reset (NRST button, or the debugger) restarts the program.
 *
 * Board: WeAct Black Pill STM32F401, 16 MHz HSI. Output: USART2 TX on PA2, 115200 8N1 (USB-serial
 * adapter RX -> PA2, GND). LED PC13 (active low): slow blink = running without a fault, solid on
 * = the fault handler has finished the dump.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

#ifndef FAULT_TEST
#define FAULT_TEST 0
#endif

/* ---- Output: printf() over a polled USART2 (BOARD: the article only says "print over UART") ---- */
static void uart_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    (void)RCC->APB1ENR;
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER2) | GPIO_MODER_MODER2_1;        /* PA2 AF7 */
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFu << 8)) | (7u << 8);
    USART2->BRR = 139;                      /* 16 MHz / 115200 = 138.9 -> mantissa 8, fraction 11 */
    USART2->CR1 = USART_CR1_TE | USART_CR1_UE;
}

static void uart_puts(const char *s)
{
    while (*s) {
        while (!(USART2->SR & USART_SR_TXE)) { }
        USART2->DR = (uint8_t)*s++;
    }
    while (!(USART2->SR & USART_SR_TC)) { }
}

static int uart_printf(const char *fmt, ...)
{
    static char buf[128];                   /* static: the handler runs on a possibly damaged stack */
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    uart_puts(buf);
    return n;
}
#define printf uart_printf

/* ---- Code from the article ---- */
__attribute__((naked))
void HardFault_Handler(void) {
    __asm volatile(
        " movs  r0, #4      \n"
        " mov   r1, lr      \n"   /* EXC_RETURN tells us which stack */
        " tst   r0, r1      \n"
        /* FIX: bit 2 of EXC_RETURN selects the stack, and the IT block is "ite" (two instructions) */
        " ite   eq          \n"
        " mrseq r0, msp     \n"   /* if bit 2 clear → MSP */
        " mrsne r0, psp     \n"   /* if bit 2 set   → PSP */
        " bl    hard_fault_capture\n"
        " b     .\n"               /* infinite loop; or call NVIC_SystemReset */
    );
}

typedef struct {
    uint32_t r0, r1, r2, r3, r12, lr, pc, psr;
} FaultStack;

void hard_fault_capture(uint32_t *sp) {
    FaultStack *frame = (FaultStack *)sp;

    /* Read fault registers */
    uint32_t cfsr = *(volatile uint32_t *)0xE000ED28;
    uint32_t hfsr = *(volatile uint32_t *)0xE000ED2C;
    uint32_t mmfar = *(volatile uint32_t *)0xE000ED34;
    uint32_t bfar  = *(volatile uint32_t *)0xE000ED38;

    /* Print over UART */
    printf("=== HardFault ===\n");
    printf("CFSR:  0x%08lX\n", (unsigned long)cfsr);
    printf("HFSR:  0x%08lX  FORCED=%lu  VECTTBL=%lu\n",
           (unsigned long)hfsr,
           (unsigned long)((hfsr >> 30) & 1),
           (unsigned long)((hfsr >> 1)  & 1));
    printf("Fault PC:  0x%08lX  (stacked)\n", (unsigned long)frame->pc);
    printf("Fault LR:  0x%08lX  (caller)\n",  (unsigned long)frame->lr);
    if (cfsr & (1 << 7))  /* MMFSR.MMARVALID */
        printf("MMFAR: 0x%08lX\n", (unsigned long)mmfar);
    if (cfsr & (1 << 15)) /* BFSR.BFARVALID  */
        printf("BFAR:  0x%08lX\n", (unsigned long)bfar);
/* ---- End of the article's code ---- */

    /* BOARD: the article's function ends here; the example also lights the LED so that "dump finished"
     * can be seen without a terminal. The handler then spins in "b ." (reset to restart). */
    led_on();
}

#ifdef FAULT_ENABLE_CONFIGURABLE
/* The article's checklist enables the BusFault/UsageFault/MemManage handlers in SCB->SHCSR. Then the
 * fault is taken in its own handler and is not escalated (HFSR.FORCED stays 0), so the capture must
 * be reached from those handlers too. */
void BusFault_Handler(void)    __attribute__((alias("HardFault_Handler")));
void UsageFault_Handler(void)  __attribute__((alias("HardFault_Handler")));
void MemManage_Handler(void)   __attribute__((alias("HardFault_Handler")));
#endif

/* ---- Faults on purpose (only when FAULT_TEST != 0) ---- */
#if FAULT_TEST != 0
static void __attribute__((noinline)) trigger_fault(void)
{
#if FAULT_TEST == 1
    /* 0x30000000 is a reserved address on the STM32F401: precise BusFault, BFAR = the address.
     * Note: address 0 would not fault here, it is an alias of flash, so a NULL read just works. */
    volatile uint32_t v = *(volatile uint32_t *)0x30000000u;
    (void)v;
#elif FAULT_TEST == 2
    SCB->CCR |= SCB_CCR_DIV_0_TRP_Msk;
    volatile int zero = 0;
    volatile int q = 100 / zero;            /* UFSR.DIVBYZERO */
    (void)q;
#elif FAULT_TEST == 3
    SCB->CCR |= SCB_CCR_UNALIGN_TRP_Msk;
    static uint8_t bytes[8] __attribute__((aligned(4)));
    volatile uint32_t w = *(volatile uint32_t *)(bytes + 1);   /* UFSR.UNALIGNED */
    (void)w;
#elif FAULT_TEST == 4
    __asm volatile (".short 0xde00");       /* UDF #0: UFSR.UNDEFINSTR */
#endif
}
#endif

int main(void)
{
#ifdef FAULT_ENABLE_CONFIGURABLE
    SCB->SHCSR |= SCB_SHCSR_USGFAULTENA_Msk | SCB_SHCSR_BUSFAULTENA_Msk | SCB_SHCSR_MEMFAULTENA_Msk;
#endif
    led_init();
    uart_init();
    printf("hardfault-debug, FAULT_TEST=%d\n", FAULT_TEST);

#if FAULT_TEST != 0
    printf("raising the fault on purpose; reset to restart\n");
    trigger_fault();
    printf("not reached if the fault was taken\n");
#endif
    for (;;) { led_blink(1, 500); }
}
