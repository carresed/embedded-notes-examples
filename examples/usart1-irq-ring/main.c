/*
 * USART at register level: BRR calculation, interrupt-driven TX/RX ring buffers and line parsing
 * (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-07-04-stm32-usart-interrupt-register-level/
 *
 * usart1_init() (BRR 0x2D9 = 115200 baud at 84 MHz), the TX/RX ring buffers, USART1_IRQHandler()
 * and process_nmea() are the article's code. Two notes (details in the README):
 *   - the article's process_nmea() shows '\n' and '\r' broken across lines; here they are the
 *     intended character constants;
 *   - the article's GPS example reads the GPS on USART2 but parses the USART1 buffer and has no
 *     USART2 handler. This example keeps one port: send NMEA-like lines to USART1 and each
 *     complete line comes back with its sentence type and length.
 * The NVIC enable for USART1 is added (the article's init does not show it).
 *
 * Board: Black Pill (STM32F401) at 84 MHz from the 25 MHz HSE (common/blackpill_clock.h).
 * Wiring: USB-serial adapter RX -> PA9, TX -> PA10, GND. Terminal at 115200 8N1, send lines
 * ending in CR/LF, e.g. "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47".
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "stm32f4xx.h"
#include "blackpill_clock.h"

static volatile uint32_t error_counter;
static volatile uint32_t rx_overflow;
static void rx_put(uint8_t byte);
static void parse_nmea_sentence(const char *line);

/* ---- Code from the article ---- */
#define USART1_BAUD_115200   0x2D9

void usart1_init(void) {
    RCC->APB2ENR  |= RCC_APB2ENR_USART1EN;
    RCC->AHB1ENR  |= RCC_AHB1ENR_GPIOAEN;
    __DSB();

    /* PA9 (TX) as alternate function push-pull */
    GPIOA->MODER   &= ~(3U << 18);
    GPIOA->MODER   |=  (2U << 18);
    GPIOA->AFR[1]  &= ~(0xF << 4);
    GPIOA->AFR[1]  |=  (7U << 4);    /* AF7 = USART1_TX */
    GPIOA->OSPEEDR |=  (3U << 18);

    /* PA10 (RX) as alternate function input */
    GPIOA->MODER   &= ~(3U << 20);
    GPIOA->MODER   |=  (2U << 20);
    GPIOA->AFR[1]  &= ~(0xF << 8);
    GPIOA->AFR[1]  |=  (7U << 8);    /* AF7 = USART1_RX */
    GPIOA->PUPDR   &= ~(3U << 20);
    GPIOA->PUPDR   |=  (1U << 20);   /* Pull-up on RX */

    USART1->CR1 = 0;
    USART1->BRR = USART1_BAUD_115200;
    USART1->CR2 = 0;                 /* 1 stop bit, async */
    USART1->CR3 = 0;                 /* No flow control */
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE
                | USART_CR1_RXNEIE;
}

#define TX_BUF_SIZE  256

static volatile uint8_t  tx_buf[TX_BUF_SIZE];
static volatile uint16_t tx_head = 0;
static volatile uint16_t tx_tail = 0;

static inline uint16_t tx_next(uint16_t i) {
    return (i + 1) & (TX_BUF_SIZE - 1);
}

void usart1_send(const uint8_t *data, uint16_t len) {
    for (uint16_t i = 0; i < len; i++) {
        uint16_t next_head = tx_next(tx_head);
        while (next_head == tx_tail); /* Block if buffer full */
        tx_buf[tx_head] = data[i];
        tx_head = next_head;
    }
    USART1->CR1 |= USART_CR1_TXEIE;
}

void USART1_IRQHandler(void) {
    /* --- Transmit (TXE) --- */
    if ((USART1->SR & USART_SR_TXE) && (USART1->CR1 & USART_CR1_TXEIE)) {
        if (tx_head != tx_tail) {
            USART1->DR = tx_buf[tx_tail] & 0xFF;
            tx_tail = tx_next(tx_tail);
        } else {
            USART1->CR1 &= ~USART_CR1_TXEIE;
        }
    }

    /* --- Receive (RXNE) --- */
    if (USART1->SR & USART_SR_RXNE) {
        uint8_t byte = USART1->DR & 0xFF;
        rx_put(byte);
    }

    /* --- Error handling --- */
    if (USART1->SR & (USART_SR_ORE | USART_SR_FE | USART_SR_NE)) {
        uint8_t dummy = USART1->DR;
        (void)dummy;
        error_counter++;
    }
}

#define RX_BUF_SIZE  512

static volatile uint8_t  rx_buf[RX_BUF_SIZE];
static volatile uint16_t rx_head = 0;
static volatile uint16_t rx_tail = 0;

static void rx_put(uint8_t byte) {
    uint16_t next = (rx_head + 1) & (RX_BUF_SIZE - 1);
    if (next != rx_tail) {
        rx_buf[rx_head] = byte;
        rx_head = next;
    } else {
        rx_overflow++;
    }
}

bool usart1_get_byte(uint8_t *byte) {
    if (rx_tail == rx_head) return false;
    *byte = rx_buf[rx_tail];
    rx_tail = (rx_tail + 1) & (RX_BUF_SIZE - 1);
    return true;
}

void process_nmea(void) {
    uint8_t byte;
    static char line[128];
    static uint8_t idx = 0;

    while (usart1_get_byte(&byte)) {
        if (byte == '\n' || idx >= sizeof(line) - 1) {
            line[idx] = '\0';
            parse_nmea_sentence(line);
            idx = 0;
        } else if (byte != '\r') {
            line[idx++] = byte;
        }
    }
}

/* ---- Demo ---- */
static void parse_nmea_sentence(const char *line)
{
    char reply[64];
    const char *type = (line[0] == '$') ? line + 1 : "?";
    int n = snprintf(reply, sizeof reply, "got %.5s (%u chars)\r\n", type, (unsigned)strlen(line));
    usart1_send((const uint8_t *)reply, (uint16_t)n);
}

int main(void)
{
    blackpill_clock_84mhz();          /* the article's BRR value assumes PCLK2 = 84 MHz */
    usart1_init();
    NVIC_SetPriority(USART1_IRQn, 5);
    NVIC_EnableIRQ(USART1_IRQn);

    static const char hello[] = "usart1-irq-ring ready\r\n";
    usart1_send((const uint8_t *)hello, sizeof hello - 1);
    for (;;) {
        process_nmea();
        __WFI();
    }
}
