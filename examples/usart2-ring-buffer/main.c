/*
 * UART with interrupts and ring buffers at register level: RX on RXNE, TX driven by the TC
 * interrupt, line-based command parser (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-04-stm32-usart-interrupt-ring-buffer/
 *
 * Everything between the "Code from the article" markers is the article's code. Changes: the
 * LED is PC13 on the Black Pill (the article toggles PA5, the Nucleo LED), rx_overflow is
 * declared, and a note on the BRR comment. main() adds the clock (APB1 = 42 MHz, as the BRR
 * value assumes), the LED pin and the NVIC enable.
 *
 * Board: Black Pill (STM32F401) at 84 MHz from the 25 MHz HSE (common/blackpill_clock.h).
 * Wiring: USB-serial adapter RX -> PA2, TX -> PA3, GND. Terminal at 115200 8N1.
 * Commands (end with Enter): help, led, hello <name>.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "stm32f4xx.h"
#include "blackpill_clock.h"

static volatile uint8_t rx_overflow;

/* ---- Code from the article ---- */
void usart_init(void)
{
    // Enable clocks: USART2 on APB1, GPIOA on AHB1
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    __DSB();

    // PA2 = TX (AF7), PA3 = RX (AF7)
    GPIOA->MODER  &= ~(GPIO_MODER_MODER2 | GPIO_MODER_MODER3);
    GPIOA->MODER  |=  (2 << GPIO_MODER_MODER2_Pos | 2 << GPIO_MODER_MODER3_Pos);
    GPIOA->AFR[0] &= ~(0xF << (2 * 4) | 0xF << (3 * 4));
    GPIOA->AFR[0] |=  (7 << (2 * 4) | 7 << (3 * 4));  // AF7 = USART2

    // 115200 baud @ 42 MHz APB1
    USART2->BRR = 42000000 / 115200;  // = 365 -> 0x16D
    // NOTE: integer division gives 364 (0x16C), not 365; the baud rate is still within 0.2%.

    // Enable USART, TX, RX, RXNE interrupt
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE |
                  USART_CR1_RXNEIE;
    // No interrupts for TX yet — we enable TCIE on demand
}

#define UART_BUF_SIZE  256   // must be power of 2
#define UART_BUF_MASK  (UART_BUF_SIZE - 1)

typedef struct {
    volatile uint16_t head;           // producer index (ISR writes here)
    volatile uint16_t tail;           // consumer index (main reads here)
    uint8_t buf[UART_BUF_SIZE];
} ringbuf_t;

static ringbuf_t rx_buf;
static ringbuf_t tx_buf;

static inline bool ringbuf_push(ringbuf_t *rb, uint8_t byte)
{
    uint16_t next = (rb->head + 1) & UART_BUF_MASK;
    if (next == rb->tail)           // full
        return false;
    rb->buf[rb->head] = byte;
    __DMB();                        // ensure byte written before head update
    rb->head = next;
    return true;
}

static inline bool ringbuf_pop(ringbuf_t *rb, uint8_t *byte)
{
    if (rb->tail == rb->head)       // empty
        return false;
    *byte = rb->buf[rb->tail];
    __DMB();
    rb->tail = (rb->tail + 1) & UART_BUF_MASK;
    return true;
}

static inline uint16_t ringbuf_avail(const ringbuf_t *rb)
{
    return (rb->head - rb->tail) & UART_BUF_MASK;
}

void USART2_IRQHandler(void)
{
    uint32_t sr = USART2->SR;

    if (sr & USART_SR_RXNE) {
        uint8_t byte = (uint8_t)(USART2->DR & 0xFF);
        if (!ringbuf_push(&rx_buf, byte)) {
            // Buffer full — byte lost. Optionally set an overflow flag.
            rx_overflow = 1;
        }
    }

    if (sr & USART_SR_TC) {
        // TX complete: if more bytes in tx_buf, send next
        uint8_t byte;
        if (ringbuf_pop(&tx_buf, &byte)) {
            USART2->DR = byte;
        } else {
            // No more data: disable TC interrupt
            USART2->CR1 &= ~USART_CR1_TCIE;
        }
    }
}

void uart_write(uint8_t byte)
{
    // Spin if TX buffer full (back-pressure)
    while (ringbuf_avail(&tx_buf) == UART_BUF_SIZE - 1) {
        // If TCIE is off and we are stuck, ensure ISR will run
        if (!(USART2->CR1 & USART_CR1_TCIE)) {
            USART2->CR1 |= USART_CR1_TCIE;
        }
    }
    ringbuf_push(&tx_buf, byte);
    // Prime the TC pump if idle
    USART2->CR1 |= USART_CR1_TCIE;
}

void uart_write_str(const char *s)
{
    while (*s) uart_write((uint8_t)*s++);
}

int uart_read(uint8_t *byte)
{
    return ringbuf_pop(&rx_buf, byte) ? 0 : -1;
}

uint16_t uart_available(void)
{
    return ringbuf_avail(&rx_buf);
}

static char line_buf[64];
static uint8_t line_pos = 0;

void process_line(const char *line)
{
    if (strcmp(line, "led") == 0) {
        GPIOC->ODR ^= GPIO_ODR_OD13;      // BOARD: Black Pill LED on PC13 (article: PA5, Nucleo LED)
        uart_write_str("LED toggled\r\n");
    } else if (strcmp(line, "help") == 0) {
        uart_write_str("Commands: led, help, hello\r\n");
    } else if (strncmp(line, "hello ", 6) == 0) {
        uart_write_str("Hi, ");
        uart_write_str(line + 6);
        uart_write_str("!\r\n");
    } else {
        uart_write_str("Unknown: ");
        uart_write_str(line);
        uart_write_str("\r\n");
    }
}

void main_loop(void)
{
    while (1) {
        uint8_t c;
        if (uart_read(&c) == 0) {
            uart_write(c);                     // echo
            if (c == '\r' || c == '\n') {
                uart_write_str("\r\n");
                line_buf[line_pos] = '\0';
                if (line_pos > 0)
                    process_line(line_buf);
                line_pos = 0;
            } else if (line_pos < sizeof(line_buf) - 1) {
                line_buf[line_pos++] = c;
            }
        }
        // Application code here — sensor polling, control loops, etc.
    }
}

/* ---- End of the article's code ---- */

int main(void)
{
    blackpill_clock_84mhz();
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN;
    __DSB();
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODER13) | GPIO_MODER_MODER13_0;

    usart_init();
    NVIC_SetPriority(USART2_IRQn, 5);
    NVIC_EnableIRQ(USART2_IRQn);

    uart_write_str("usart2-ring-buffer ready, type help\r\n");
    main_loop();
}
