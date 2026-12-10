/*
 * SPI1 master, full duplex, at register level: pin setup, CR1/CR2, blocking and
 * interrupt-driven exchange, MAX31865-style register read (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-07-02-stm32-spi-register-master-full-duplex/
 *
 * Steps 1-4 are in spi_init(); spi_write_read(), spi_start_transfer(), SPI1_IRQHandler() and the
 * MAX31865 functions are the article's code. Changes, each marked "FIX" (details in the README;
 * the article has the same corrections since 2026-12-10):
 *   - the SPI1 clock enable (RCC_APB2ENR_SPI1EN) was missing in the article;
 *   - the article used macro names that do not exist in the CMSIS headers (GPIO_MODER_MODERx_AF,
 *     GPIO_PUPDR_PUPDRx_Msk, GPIO_PUPDR_PUPDR6_PullUp); here the real ones;
 *   - spi_start_transfer() must set RXNEIE again: the completion path clears it, so the second
 *     interrupt-driven transfer would never receive anything;
 *   - max31865_read_reg() returned rx[0] << 8 | rx[1]; rx[0] is the byte clocked in while the
 *     address goes out, the register value is rx[1].
 *
 * Board: Black Pill (STM32F401) at 84 MHz, SPI1 on APB2 -> BR = 011 (/16) = 5.25 MHz, mode 0.
 * Pins: PA5 SCK, PA6 MISO, PA7 MOSI, PA4 CS (GPIO).
 * Test: jumper PA7 (MOSI) -> PA6 (MISO). The program sends a pattern with the blocking function and
 * twice with the interrupt-driven one; the LED (PC13) turns on if everything came back equal.
 * Debugger: `loopback_ok` = 3 (bit mask of passed tests). Without the jumper the LED stays off.
 * With a MAX31865 on the bus instead of the jumper, `max31865_config` holds the register 0x00
 * (0x00 after reset).
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_clock.h"
#include "blackpill_led.h"

/* ---- Code from the article ---- */
static void spi_init(void)
{
    /* Step 1: GPIO configuration */
    /* Enable GPIOA clock */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;               /* FIX: SPI1 clock (missing in the article) */
    (void)RCC->APB2ENR;

    /* PA5 (SCK), PA7 (MOSI): AF5, push-pull, high speed */
    GPIOA->MODER   &= ~(GPIO_MODER_MODER5_Msk | GPIO_MODER_MODER7_Msk);
    GPIOA->MODER   |=  (GPIO_MODER_MODER5_1 | GPIO_MODER_MODER7_1);           /* FIX: AF = 10 */
    GPIOA->AFR[0]  |=  (5 << GPIO_AFRL_AFSEL5_Pos) | (5 << GPIO_AFRL_AFSEL7_Pos);
    GPIOA->OSPEEDR |=  (GPIO_OSPEEDER_OSPEEDR5 | GPIO_OSPEEDER_OSPEEDR7);
    GPIOA->PUPDR   &= ~(GPIO_PUPDR_PUPD5_Msk | GPIO_PUPDR_PUPD7_Msk); /* no pull */    /* FIX: PUPD names */

    /* PA6 (MISO): AF5, input, pull-up */
    GPIOA->MODER   &= ~GPIO_MODER_MODER6_Msk;
    GPIOA->MODER   |=  GPIO_MODER_MODER6_1;                                   /* FIX: AF = 10 */
    GPIOA->AFR[0]  |=  (5 << GPIO_AFRL_AFSEL6_Pos);
    GPIOA->PUPDR   &= ~GPIO_PUPDR_PUPD6_Msk;
    GPIOA->PUPDR   |=  GPIO_PUPDR_PUPD6_0;                                    /* FIX: pull-up = 01 */

    /* Step 2: CR1 -- clock, polarity, phase, master mode, and bus management */
    /* Disable SPI1 before config */
    SPI1->CR1 &= ~SPI_CR1_SPE;

    /* Baud rate: 84 MHz / 16 = 5.25 MHz -> BR[2:0] = 011 */
    /* CPOL=0, CPHA=0 (SPI mode 0) */
    /* MSTR=1 (master mode), SSI=1 (internal NSS high for master) */
    /* SSM=1 (software NSS management -- avoids MODE fault) */
    /* DFF=0 (8-bit data), LSBFIRST=0 (MSB first) */
    SPI1->CR1 = (0x3 << SPI_CR1_BR_Pos)
              | SPI_CR1_MSTR
              | SPI_CR1_SSI
              | SPI_CR1_SSM;

    /* Step 3: CR2 -- interrupt enables and SSOE */
    /* Enable RX buffer not empty interrupt */
    /* TX buffer empty and error interrupts are optional */
    SPI1->CR2 = SPI_CR2_RXNEIE;

    /* Step 4: Enable SPI and verify */
    SPI1->CR1 |= SPI_CR1_SPE;  /* Enable SPI1 */

    /* Verify by reading SR -- SPE should go high */
    volatile uint32_t sr = SPI1->SR;
    (void)sr; /* discard, used for read side-effect */
}

static void spi_write_read(SPI_TypeDef *spi, uint8_t *tx, uint8_t *rx, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) {
        /* Wait for TXE */
        while (!(spi->SR & SPI_SR_TXE));

        /* Write TX byte */
        *(volatile uint8_t *)&spi->DR = tx[i];

        /* Wait for RXNE */
        while (!(spi->SR & SPI_SR_RXNE));

        /* Read RX byte */
        rx[i] = *(volatile uint8_t *)&spi->DR;
    }

    /* Wait for BSY to clear -- ensures last byte finished shifting */
    while (spi->SR & SPI_SR_BSY);
}

#define SPI_TX_BUF_SIZE  256
#define SPI_RX_BUF_SIZE  256

static volatile uint8_t  spi_tx_buf[SPI_TX_BUF_SIZE];
static volatile uint8_t  spi_rx_buf[SPI_RX_BUF_SIZE];
static volatile uint32_t spi_tx_idx, spi_rx_idx, spi_xfer_len;
static volatile uint8_t  spi_busy;

void spi_start_transfer(SPI_TypeDef *spi,
                        uint8_t *tx, uint8_t *rx, uint32_t len) {
    (void)rx;   /* the received bytes are in spi_rx_buf */
    /* Prevent re-entry */
    if (spi_busy) while(spi_busy);

    /* Copy pointers (or use double-buffer) */
    for (uint32_t i = 0; i < len; i++) {
        spi_tx_buf[i] = tx[i];
        spi_rx_buf[i] = 0;
    }
    spi_tx_idx = 0;
    spi_rx_idx = 0;
    spi_xfer_len = len;
    spi_busy = 1;

    /* FIX: the completion path below clears RXNEIE, so enable it for every transfer */
    spi->CR2 |= SPI_CR2_RXNEIE;

    /* Write first byte to kick off the clock */
    while (!(spi->SR & SPI_SR_TXE));
    *(volatile uint8_t *)&spi->DR = spi_tx_buf[spi_tx_idx++];

    /* Enable TXEIE to get interrupt for subsequent bytes */
    spi->CR2 |= SPI_CR2_TXEIE;
}

void SPI1_IRQHandler(void) {
    uint32_t sr = SPI1->SR;

    if (sr & SPI_SR_RXNE) {
        /* Read received byte */
        spi_rx_buf[spi_rx_idx++] = *(volatile uint8_t *)&SPI1->DR;
    }

    if (sr & SPI_SR_TXE) {
        if (spi_tx_idx < spi_xfer_len) {
            *(volatile uint8_t *)&SPI1->DR = spi_tx_buf[spi_tx_idx++];
        } else {
            /* All TX done -- disable TXEIE */
            SPI1->CR2 &= ~SPI_CR2_TXEIE;
        }
    }

    if (sr & (SPI_SR_OVR | SPI_SR_MODF | SPI_SR_CRCERR | SPI_SR_FRE)) {
        /* Error handling -- at minimum log and reset */
        SPI1->CR1 &= ~SPI_CR1_SPE;   /* Disable SPI */
        (void)SPI1->SR;               /* Read SR then DR clears OVR */
        (void)*(volatile uint8_t *)&SPI1->DR;
        SPI1->CR1 |= SPI_CR1_SPE;    /* Re-enable */
        spi_busy = 0;
        return;
    }

    /* Check if transaction is complete */
    if (spi_rx_idx == spi_xfer_len) {
        while (SPI1->SR & SPI_SR_BSY);  /* Wait final shift */
        SPI1->CR2 &= ~(SPI_CR2_RXNEIE | SPI_CR2_TXEIE);
        spi_busy = 0;
        /* Optional: call completion callback */
    }
}

static void max31865_init(void) {
    spi_init(); /* Configure SPI1 as above, mode 0, 5.25 MHz */
    /* Assert CS manually (PA4 as GPIO) */
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER4) | GPIO_MODER_MODER4_0;   /* glue: PA4 output */
    GPIOA->BSRR = GPIO_BSRR_BR4; /* CS low */
}

static uint16_t max31865_read_reg(uint8_t reg_addr) {
    uint8_t tx[2], rx[2];
    uint16_t result;

    reg_addr &= 0x7F; /* Clear R/W bit for read */
    tx[0] = reg_addr;
    tx[1] = 0;       /* Dummy byte to generate clocks for response */

    GPIOA->BSRR = GPIO_BSRR_BR4; /* CS low */
    spi_write_read(SPI1, tx, rx, 2);
    GPIOA->BSRR = GPIO_BSRR_BS4; /* CS high */

    result = rx[1];   /* FIX: rx[0] was clocked in while the address went out; the data is rx[1] */
    return result;
}
/* ---- End of the article's code ---- */

static volatile uint32_t loopback_ok;
static volatile uint16_t max31865_config;

int main(void)
{
    blackpill_clock_84mhz();
    led_init();
    max31865_init();

    static const uint8_t pattern[16] = { 0xA5, 0x5A, 0x01, 0xFE, 0x80, 0x7F, 0x00, 0xFF,
                                         0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0 };
    uint8_t tx[16], rx[16];

    /* Test 1: blocking, interrupts masked at the NVIC (RXNEIE is on from spi_init()). */
    for (int i = 0; i < 16; i++) tx[i] = pattern[i];
    spi_write_read(SPI1, tx, rx, 16);
    int ok = 1;
    for (int i = 0; i < 16; i++) if (rx[i] != pattern[i]) ok = 0;
    if (ok) loopback_ok |= 1u;

    /* Tests 2 and 3: interrupt-driven, twice: the second one needs RXNEIE set again. */
    NVIC_SetPriority(SPI1_IRQn, 5);
    NVIC_EnableIRQ(SPI1_IRQn);
    ok = 1;
    for (int run = 0; run < 2; run++) {
        spi_start_transfer(SPI1, tx, rx, 16);
        uint32_t guard = 0;
        while (spi_busy && ++guard < 2000000u) { }
        if (spi_busy) { ok = 0; break; }
        for (int i = 0; i < 16; i++) if (spi_rx_buf[i] != pattern[i]) ok = 0;
    }
    if (ok) loopback_ok |= 2u;

    NVIC_DisableIRQ(SPI1_IRQn);
    max31865_config = max31865_read_reg(0x00);

    for (;;) {
        if (loopback_ok == 3u) led_on(); else led_off();
    }
}
