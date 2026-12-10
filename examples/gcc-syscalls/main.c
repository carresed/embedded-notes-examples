/*
 * Own newlib syscalls for bare-metal STM32: printf() over USART1, a bounded _sbrk (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-08-arm-gcc-syscalls-not-implemented/
 *
 * The article's syscalls are used with the correct _sbrk (see the README). No libnosys is linked, so
 * there are no "is not implemented and will always fail" warnings. The shared common/syscalls.c is
 * removed from this target in CMakeLists.txt, otherwise the symbols would be defined twice.
 *
 * Board: WeAct Black Pill STM32F401, 16 MHz HSI. USART1 TX on PA9, 115200 8N1 (USB-serial adapter
 * RX -> PA9, GND). The program prints a line and mallocs a few blocks; the LED PC13 (active low)
 * blinks fast if malloc() behaves (blocks inside RAM, below the stack reserve, and an oversized
 * request fails with NULL instead of corrupting the stack), slow-and-solid-on if not.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */
int _write(int file, char *ptr, int len) {
    (void)file;
    for (int i = 0; i < len; i++) {
        while (!(USART1->SR & USART_SR_TXE));
        USART1->DR = (uint8_t)ptr[i];
    }
    return len;
}

void *_sbrk(int incr) {
    /* FIX: the article started the heap at _estack (the top of RAM, i.e. the stack) and had no
     * limit; the heap starts at the end of .bss ("end") and stops at the stack reserve. */
    extern char end, _estack, _Min_Stack_Size;   /* from the linker script */
    static char *heap_end = &end;
    char *limit = &_estack - (unsigned)&_Min_Stack_Size;
    char *prev_heap_end = heap_end;
    if (heap_end + incr > limit) { errno = ENOMEM; return (void*)-1; }
    heap_end += incr;
    return (void*)prev_heap_end;
}

int _close(int f) { (void)f; return -1; }
int _fstat(int f, struct stat *st) { (void)f; st->st_mode = S_IFCHR; return 0; }
int _isatty(int f) { (void)f; return 1; }
int _lseek(int f, int p, int d) { (void)f; (void)p; (void)d; return 0; }
int _read(int f, char *p, int len) { (void)f; (void)p; (void)len; return 0; }
int _getpid(void) { return 1; }
int _kill(int p, int s) { (void)p; (void)s; return -1; }
/* ---- End of the article's code ---- */

/* BOARD: _exit is also needed by newlib (the article does not list it); stay here forever. */
void _exit(int status) { (void)status; for (;;) { } }

static void usart1_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    (void)RCC->APB2ENR;
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER9) | GPIO_MODER_MODER9_1;     /* PA9 AF7 */
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFu << 4)) | (7u << 4);
    USART1->BRR = 139;                      /* 16 MHz / 115200 = 138.9 (APB2 = 16 MHz) */
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE;
}

int main(void)
{
    extern char end, _estack, _Min_Stack_Size;
    led_init();
    usart1_init();
    setvbuf(stdout, NULL, _IONBF, 0);       /* unbuffered: the text appears at once */
    printf("gcc-syscalls: heap %p .. %p\r\n", (void *)&end, (void *)(&_estack - (unsigned)&_Min_Stack_Size));

    char *a = malloc(100);
    char *b = malloc(1000);
    char *huge = malloc(1024u * 1024u);     /* larger than the whole RAM: must fail cleanly */
    printf("a=%p b=%p huge=%p\r\n", (void *)a, (void *)b, (void *)huge);

    char *lo = &end, *hi = &_estack - (unsigned)&_Min_Stack_Size;
    int ok = a && b && !huge && a >= lo && b > a && (b + 1000) <= hi;
    printf(ok ? "PASS\r\n" : "FAIL\r\n");
    for (;;) {
        if (ok) led_blink(1, 100);
        else { led_on(); delay_ms(1000); led_off(); delay_ms(100); }
    }
}
