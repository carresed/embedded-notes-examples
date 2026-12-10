/*
 * SPI1 master with DMA at register level: baud rate selection, software NSS, polling and DMA
 * full-duplex transfers (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-07-stm32-spi-master-register-dma/
 *
 * The "Code from the article" block is the article's: spi_transfer_byte(), spi1_dma_fullduplex(),
 * the DMA2 Stream 0 handler and spi1_master_init(). The article was corrected on 2026-12-10;
 * the points that were wrong are marked "FIX" (details in the README): the BR[2:0] encoding
 * (the table was off by one step), the DMA data sizes (MSIZE/PSIZE = 01 is 16-bit, not 8-bit),
 * the MODER writes that left PA5 (SCK) as an input, OSPEEDR not covering PA7, stale DMA flags
 * and the missing NVIC enable.
 * Glue / BOARD changes: cs_select()/cs_deselect() use BSRR instead of the HAL call, the handler sets
 * a completion flag, and main() adds the clock and the test.
 *
 * Board: Black Pill (STM32F401) at 84 MHz; SPI1 on APB2 = 84 MHz, /16 = 5.25 MHz, mode 0.
 * Pins: PA5 SCK, PA6 MISO, PA7 MOSI, PA4 CS (software, GPIO).
 * Test: jumper PA7 (MOSI) -> PA6 (MISO). main() runs the polling function and then three DMA
 * transfers of 4 bytes (the second and third prove the flags are cleared correctly); the LED
 * (PC13) turns on if every transfer returned what was sent. Debugger: `passed` = 4.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_clock.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */
#define SPI_BAUD_10MHZ  (SPI_CR1_BR_1)  /* /8: 84 / 8 = 10.5 MHz (not used below) */

/* Drive CS as a regular GPIO */
/* BOARD/glue: the article calls HAL_GPIO_WritePin(); registers are used here instead. */
void cs_select(void)   { GPIOA->BSRR = GPIO_BSRR_BR4; }
void cs_deselect(void) { GPIOA->BSRR = GPIO_BSRR_BS4; }

static volatile uint8_t dma_done;

static uint8_t spi_transfer_byte(SPI_TypeDef *spi, uint8_t tx)
{
    /* Wait for TXE (transmit buffer empty) */
    while (!(spi->SR & SPI_SR_TXE));
    spi->DR = tx;
    /* Wait for RXNE (receive buffer not empty) */
    while (!(spi->SR & SPI_SR_RXNE));
    return (uint8_t)spi->DR;
}

void spi1_dma_fullduplex(uint8_t *txbuf, uint8_t *rxbuf, uint16_t len)
{
    /* 1. Enable SPI1 DMA requests */
    SPI1->CR2 |= SPI_CR2_TXDMAEN | SPI_CR2_RXDMAEN;

    /* 2. Configure RX DMA stream (DMA2 Stream 0, Channel 3) */
    DMA2_Stream0->CR = 0;  /* reset */
    DMA2_Stream0->NDTR = len;
    DMA2_Stream0->PAR  = (uint32_t)&SPI1->DR;
    DMA2_Stream0->M0AR = (uint32_t)rxbuf;
    DMA2_Stream0->CR = DMA_SxCR_CHSEL_1 | DMA_SxCR_CHSEL_0   /* ch 3 */
                     /* FIX: MSIZE = PSIZE = 00 is 8-bit; the article had MSIZE_0 | PSIZE_0 (16-bit) */
                     | DMA_SxCR_MINC | DMA_SxCR_TCIE;         /* inc + irq */

    /* 3. Configure TX DMA stream (DMA2 Stream 3, Channel 3) */
    DMA2_Stream3->CR = 0;
    DMA2_Stream3->NDTR = len;
    DMA2_Stream3->PAR  = (uint32_t)&SPI1->DR;
    DMA2_Stream3->M0AR = (uint32_t)txbuf;
    DMA2_Stream3->CR = DMA_SxCR_CHSEL_1 | DMA_SxCR_CHSEL_0   /* ch 3 */
                     /* FIX: 8-bit, see above */
                     | DMA_SxCR_MINC | DMA_SxCR_DIR_0;        /* mem-to-per */

    /* FIX: clear stale flags of both streams: required before setting EN */
    DMA2->LIFCR = DMA_LIFCR_CFEIF0 | DMA_LIFCR_CDMEIF0 | DMA_LIFCR_CTEIF0 | DMA_LIFCR_CHTIF0 | DMA_LIFCR_CTCIF0
                | DMA_LIFCR_CFEIF3 | DMA_LIFCR_CDMEIF3 | DMA_LIFCR_CTEIF3 | DMA_LIFCR_CHTIF3 | DMA_LIFCR_CTCIF3;

    /* 4. Enable streams */
    DMA2_Stream0->CR |= DMA_SxCR_EN;
    DMA2_Stream3->CR |= DMA_SxCR_EN;
}

void DMA2_Stream0_IRQHandler(void)
{
    if (DMA2->LISR & DMA_LISR_TCIF0) {
        DMA2->LIFCR |= DMA_LIFCR_CTCIF0;
        SPI1->CR2 &= ~(SPI_CR2_TXDMAEN | SPI_CR2_RXDMAEN);
        DMA2_Stream0->CR &= ~DMA_SxCR_EN;
        DMA2_Stream3->CR &= ~DMA_SxCR_EN;
        while (SPI1->SR & SPI_SR_BSY);   /* last bit shifted out */
        cs_deselect();
        /* Signal completion to main loop or RTOS task */
        dma_done = 1;
    }
}

void spi1_master_init(void)
{
    /* Enable clocks: SPI1, GPIOA (SCK, MOSI, MISO, CS), DMA2 */
    RCC->AHB1ENR  |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB2ENR  |= RCC_APB2ENR_SPI1EN;
    RCC->AHB1ENR  |= RCC_AHB1ENR_DMA2EN;

    /* GPIO: PA5=SCK, PA7=MOSI, PA6=MISO, PA4=CS */
    /* FIX: the article's MODER writes left PA5 as an input; PA4 output, PA5-PA7 AF */
    GPIOA->MODER  &= ~((0x3u << 8) | (0x3u << 10) | (0x3u << 12) | (0x3u << 14));
    GPIOA->MODER  |=  (0x1u << 8) | (0x2u << 10) | (0x2u << 12) | (0x2u << 14);
    GPIOA->AFR[0] |=  (0x5u << 20) | (0x5u << 24) | (0x5u << 28); /* AF5 */
    GPIOA->OSPEEDR |= 0xFF00;       /* high speed; FIX: 0x3F00 did not include PA7 */
    cs_deselect();

    /* SPI1: master, /16 -> 84/16 = 5.25 MHz, Mode 0, 8-bit, SSM */
    SPI1->CR1 = SPI_CR1_MSTR
              | SPI_CR1_BR_1 | SPI_CR1_BR_0  /* /16: FIX, BR = 011 (the article had BR_2 = /32) */
              | SPI_CR1_SSM | SPI_CR1_SSI   /* software NSS */
              | SPI_CR1_SPE;               /* enable */
    SPI1->CR2 = 0;  /* no interrupts, no DMA yet */
    NVIC_EnableIRQ(DMA2_Stream0_IRQn);  /* FIX: for the TCIE interrupt */
}

uint8_t tx_buf[4] = {0x00, 0x00, 0x00, 0x00};  /* dummy bytes to clock */
uint8_t rx_buf[4] = {0};
/* ---- End of the article's code ---- */

static volatile uint32_t passed;

int main(void)
{
    blackpill_clock_84mhz();
    led_init();
    spi1_master_init();

    /* Polling transfer of one byte */
    cs_select();
    uint8_t r = spi_transfer_byte(SPI1, 0xA5);
    cs_deselect();
    if (r == 0xA5) passed++;

    /* Three DMA transfers with different patterns */
    for (uint8_t run = 0; run < 3; run++) {
        for (int i = 0; i < 4; i++) { tx_buf[i] = (uint8_t)(0x11 * (run + 1) + i); rx_buf[i] = 0; }
        dma_done = 0;
        cs_select();
        spi1_dma_fullduplex(tx_buf, rx_buf, 4);
        uint32_t guard = 0;
        while (!dma_done && ++guard < 2000000u) { }   /* wait for the completion interrupt */
        int ok = dma_done;
        for (int i = 0; i < 4; i++) if (rx_buf[i] != tx_buf[i]) ok = 0;
        if (ok) passed++;
    }

    for (;;) {
        if (passed == 4) led_on(); else led_off();
    }
}
