/*
 * Variable-length UART reception with circular DMA + IDLE line detection (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-12-01-stm32-uart-dma-idle-line-variable-length/
 *
 * USART2 RX (PA3) is received by DMA1 Stream 5 (channel 4) into a circular buffer. New data is
 * handed to app_rx() on three events: DMA half transfer, DMA transfer complete and UART IDLE
 * line. app_rx() copies it to a small FIFO and the main loop echoes it back on USART2 TX (PA2).
 *
 * Board: any STM32F401 (e.g. Black Pill) running on the 16 MHz HSI (no clock setup).
 * Wiring: USB-serial adapter RX -> PA2, TX -> PA3, GND -> GND. Terminal at 115200 8N1.
 */
#include <stddef.h>
#include <stdint.h>
#include "stm32f4xx.h"

#define PCLK1_HZ    16000000u   /* HSI, AHB and APB1 prescalers = 1 after reset */
#define BAUD        115200u

/* ---- Echo FIFO between the interrupts (producer) and main (consumer) ---- */
#define FIFO_SIZE 512u          /* power of two */
static uint8_t fifo[FIFO_SIZE];
static volatile uint32_t fifo_head, fifo_tail;

static void app_rx(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        uint32_t next = (fifo_head + 1u) & (FIFO_SIZE - 1u);
        if (next == fifo_tail) {
            return;             /* FIFO full: drop (a real application would count this) */
        }
        fifo[fifo_head] = data[i];
        fifo_head = next;
    }
}

/* ---- Code from the article ---- */
#define RX_BUF_SIZE 256u
static uint8_t rx_buf[RX_BUF_SIZE];
static volatile size_t rx_old_pos;

static void uart2_gpio_baud_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    /* PA2 = USART2_TX, PA3 = USART2_RX: alternate function 7, pull-up on RX */
    GPIOA->MODER = (GPIOA->MODER & ~(GPIO_MODER_MODER2 | GPIO_MODER_MODER3))
                 | GPIO_MODER_MODER2_1 | GPIO_MODER_MODER3_1;
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(GPIO_AFRL_AFSEL2 | GPIO_AFRL_AFSEL3))
                  | (7u << GPIO_AFRL_AFSEL2_Pos) | (7u << GPIO_AFRL_AFSEL3_Pos);
    GPIOA->PUPDR = (GPIOA->PUPDR & ~GPIO_PUPDR_PUPD3) | GPIO_PUPDR_PUPD3_0;
    /* Oversampling by 16: USARTDIV = fPCLK / baud, rounded (16 MHz / 115200 = 138.9 -> 139) */
    USART2->BRR = (PCLK1_HZ + BAUD / 2u) / BAUD;
    USART2->CR1 |= USART_CR1_TE;
}

void uart2_rx_dma_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    uart2_gpio_baud_init();

    DMA1_Stream5->CR &= ~DMA_SxCR_EN;              /* stream must be disabled */
    while (DMA1_Stream5->CR & DMA_SxCR_EN) { }      /* ...and confirmed disabled */
    DMA1->HIFCR = DMA_HIFCR_CTCIF5 | DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTEIF5
                | DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CFEIF5;

    DMA1_Stream5->PAR  = (uint32_t)&USART2->DR;
    DMA1_Stream5->M0AR = (uint32_t)rx_buf;
    DMA1_Stream5->NDTR = RX_BUF_SIZE;
    DMA1_Stream5->CR   = (4u << DMA_SxCR_CHSEL_Pos)  /* channel 4 = USART2_RX */
                       | DMA_SxCR_MINC                 /* memory increment      */
                       | DMA_SxCR_CIRC                 /* circular mode         */
                       | DMA_SxCR_HTIE | DMA_SxCR_TCIE /* half / full events    */
                       | DMA_SxCR_PL_1;                /* high priority         */
                       /* DIR = 00: peripheral-to-memory, 8-bit sizes */
    DMA1_Stream5->CR  |= DMA_SxCR_EN;

    USART2->CR3 |= USART_CR3_DMAR;                    /* RX requests go to DMA */
    USART2->CR1 |= USART_CR1_IDLEIE | USART_CR1_RE | USART_CR1_UE;

    NVIC_SetPriority(DMA1_Stream5_IRQn, 5);
    NVIC_SetPriority(USART2_IRQn, 5);                 /* same priority: no preemption */
    NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    NVIC_EnableIRQ(USART2_IRQn);
}

static void rx_check(void)
{
    size_t pos = RX_BUF_SIZE - DMA1_Stream5->NDTR;
    if (pos == RX_BUF_SIZE) {
        pos = 0;                         /* NDTR reloaded: position wraps to 0 */
    }
    if (pos != rx_old_pos) {
        if (pos > rx_old_pos) {
            app_rx(&rx_buf[rx_old_pos], pos - rx_old_pos);          /* linear */
        } else {
            app_rx(&rx_buf[rx_old_pos], RX_BUF_SIZE - rx_old_pos);  /* tail   */
            if (pos > 0) {
                app_rx(&rx_buf[0], pos);                            /* head   */
            }
        }
        rx_old_pos = pos;
    }
}

void DMA1_Stream5_IRQHandler(void)
{
    uint32_t hisr = DMA1->HISR;
    if (hisr & DMA_HISR_HTIF5) { DMA1->HIFCR = DMA_HIFCR_CHTIF5; rx_check(); }
    if (hisr & DMA_HISR_TCIF5) { DMA1->HIFCR = DMA_HIFCR_CTCIF5; rx_check(); }
    if (hisr & DMA_HISR_TEIF5) { DMA1->HIFCR = DMA_HIFCR_CTEIF5; /* log + restart */ }
}

void USART2_IRQHandler(void)
{
    if ((USART2->CR1 & USART_CR1_IDLEIE) && (USART2->SR & USART_SR_IDLE)) {
        (void)USART2->DR;                /* SR read above + DR read clears IDLE (F4) */
        rx_check();
    }
}

/* ---- Main: echo everything received ---- */
static void uart2_putc(uint8_t c)
{
    while (!(USART2->SR & USART_SR_TXE)) { }
    USART2->DR = c;
}

int main(void)
{
    uart2_rx_dma_init();
    for (;;) {
        while (fifo_tail != fifo_head) {
            uart2_putc(fifo[fifo_tail]);
            fifo_tail = (fifo_tail + 1u) & (FIFO_SIZE - 1u);
        }
        __WFI();                         /* sleep until the next DMA/IDLE interrupt */
    }
}
