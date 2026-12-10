/*
 * I2C v2 master at register level: TIMINGR, transmit and register-read sequences, error flags
 * (STM32G474, I2C1, 170 MHz).
 * Article: https://blog.carrese.eu/articles/2026-06-25-stm32-i2c-master-register-error-handling/
 *
 * The "Code from the article" block is the article's I2C_Master_Transmit(),
 * I2C_Master_Read_Register(), and the TIMINGR/TIMEOUTR setup from its main() (as corrected on
 * 2026-12-10). Marked changes: "FIX" = corrected in the article, "EXAMPLE" = counter added so the
 * result can be seen (the article's functions return void and swallow the error).
 * Left out: I2C_Bus_Recovery() and I2C_Reset() (they use ST HAL calls, which are not part of
 * this build) and the STTS751 sensor code.
 *
 * Board: NUCLEO-G474RE, 170 MHz from HSI16 + PLL (BOARD glue below), PCLK1 = 170 MHz, I2C1 kernel
 * clock = PCLK1 (reset default). SCL = PB6, SDA = PB7 (AF4), internal pull-ups.
 * Test without a slave: leave PB6/PB7 unconnected (nothing answers at 0x4C, so the address byte
 * is NACKed). The internal pull-ups (~40 kOhm) are weak for 400 kHz; 4.7 kOhm to 3.3 V on both
 * lines gives clean edges. Result: LD2 (PA5) on = NACK seen on the missing address; fast blink =
 * something ACKed 0x4C (a device is on the bus). Debugger: nack_count, last_result.
 */
#include <stdint.h>
#include "stm32g4xx.h"

static volatile uint32_t tick_ms;
void SysTick_Handler(void) { tick_ms++; }
static uint32_t HAL_GetTick(void) { return tick_ms; }

/* BOARD: 170 MHz = HSI16 / 4 * 85 / 2, range 1 boost (R1MODE = 0 at reset), 8 wait states. */
static void clock_170mhz(void)
{
    FLASH->ACR = FLASH_ACR_LATENCY_8WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI | (3U << RCC_PLLCFGR_PLLM_Pos) /* M = 4 */
                 | (85U << RCC_PLLCFGR_PLLN_Pos) | RCC_PLLCFGR_PLLREN;    /* R = /2 */
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {}
    RCC->CFGR = RCC_CFGR_HPRE_DIV2;                       /* intermediate step: HCLK = 85 MHz */
    RCC->CFGR = RCC_CFGR_HPRE_DIV2 | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {}
    for (volatile int i = 0; i < 200; i++) {}             /* > 1 us before the last step */
    RCC->CFGR = RCC_CFGR_SW_PLL;                          /* HCLK = PCLK1 = PCLK2 = 170 MHz */
}

#define LED_PIN 5U /* LD2 = PA5 */

volatile uint32_t nack_count;   /* EXAMPLE */
volatile int last_result;       /* EXAMPLE: 1 = NACK seen on both transfers */

/* The article's functions call this but do not define it. */
static void I2C_ClearError(I2C_TypeDef *i2c)
{
    i2c->ICR = I2C_ICR_ARLOCF | I2C_ICR_BERRCF | I2C_ICR_TIMOUTCF | I2C_ICR_OVRCF;
}

/* ---- Code from the article ---- */
void I2C_Master_Transmit(I2C_TypeDef *i2c, uint8_t dev_addr,
                         uint8_t *data, uint16_t len, uint32_t timeout_ms)
{
    uint32_t tickstart = HAL_GetTick();

    /* Wait for bus idle */
    while (i2c->ISR & I2C_ISR_BUSY) {
        if (HAL_GetTick() - tickstart > timeout_ms) { return; /* timeout */ }
    }

    /* Clear any stale flags */
    i2c->ICR |= I2C_ICR_NACKCF | I2C_ICR_ARLOCF | I2C_ICR_BERRCF
             | I2C_ICR_OVRCF | I2C_ICR_TIMOUTCF;

    /* Set slave address + direction (write = 0) + NBYTES + START */
    i2c->CR2 = (dev_addr << 1)                /* SADD[7:1] */
             | (len << 16)                     /* NBYTES */
             | I2C_CR2_START                    /* Generate START */
             | I2C_CR2_AUTOEND;                 /* Auto STOP after NBYTES */

    for (uint16_t i = 0; i < len; i++) {
        /* Wait for TXIS (transmit interrupt status) */
        while (!(i2c->ISR & I2C_ISR_TXIS)) {
            /* Check NACK */
            if (i2c->ISR & I2C_ISR_NACKF) {
                i2c->ICR = I2C_ICR_NACKCF;
                nack_count++;   /* EXAMPLE */
                return; /* NACK: slave did not ACK address or data */
            }
            /* Check other errors */
            if (i2c->ISR & (I2C_ISR_ARLO | I2C_ISR_BERR | I2C_ISR_TIMEOUT)) {
                I2C_ClearError(i2c);
                return;
            }
            if (HAL_GetTick() - tickstart > timeout_ms) { return; }
        }
        i2c->TXDR = data[i];
    }

    /* Wait for transfer complete (TC or TC flag) */
    while (!(i2c->ISR & (I2C_ISR_TC | I2C_ISR_STOPF))) {
        if (HAL_GetTick() - tickstart > timeout_ms) { return; }
    }
    i2c->ICR = I2C_ICR_STOPCF; /* Clear STOP flag */
}

void I2C_Master_Read_Register(I2C_TypeDef *i2c, uint8_t dev_addr,
                              uint8_t reg_addr, uint8_t *rx_buf, uint16_t len,
                              uint32_t timeout_ms)
{
    uint32_t tickstart = HAL_GetTick();

    while (i2c->ISR & I2C_ISR_BUSY) {
        if (HAL_GetTick() - tickstart > timeout_ms) return;
    }
    i2c->ICR |= I2C_ICR_NACKCF | I2C_ICR_ARLOCF | I2C_ICR_BERRCF
             | I2C_ICR_OVRCF | I2C_ICR_TIMOUTCF;

    /* Phase 1: write register address (1 byte) without STOP */
    i2c->CR2 = (dev_addr << 1) | (1 << 16) | I2C_CR2_START;   /* FIX: no NOSTRETCH here */
    /* No AUTOEND: TC is set after the byte and SCL is held low until the RESTART */

    while (!(i2c->ISR & I2C_ISR_TXIS)) {
        if (i2c->ISR & I2C_ISR_NACKF) {
            i2c->ICR = I2C_ICR_NACKCF;
            nack_count++;   /* EXAMPLE */
            return;
        }
        if (HAL_GetTick() - tickstart > timeout_ms) return;
    }
    i2c->TXDR = reg_addr;

    /* Wait for TC (transfer complete, no STOP generated) */
    while (!(i2c->ISR & I2C_ISR_TC)) {
        if (HAL_GetTick() - tickstart > timeout_ms) return;
    }

    /* Phase 2: read len bytes with RESTART + NACK on last byte */
    i2c->CR2 = (dev_addr << 1) | I2C_CR2_RD_WRN   /* Set read direction */
             | (len << 16) | I2C_CR2_START | I2C_CR2_AUTOEND;

    for (uint16_t i = 0; i < len; i++) {
        while (!(i2c->ISR & I2C_ISR_RXNE)) {
            if (i2c->ISR & I2C_ISR_NACKF) { i2c->ICR = I2C_ICR_NACKCF; nack_count++; return; }
            if (HAL_GetTick() - tickstart > timeout_ms) return;
        }
        rx_buf[i] = i2c->RXDR; /* Read clears RXNE automatically */
    }
}

static void i2c1_init(void)
{
    /* I2C1 init at register level */
    I2C1->CR1 = 0;
    I2C1->TIMINGR = (3 << 28) | (0xC << 20) | (0x5 << 16)   /* FIX: 0x30C5293F, see README */
                  | (0x29 << 8) | (0x3F << 0);

    /* Enable clock stretch timeout */
    I2C1->TIMEOUTR = (0x0FFF << 0) | I2C_TIMEOUTR_TIMOUTEN; /* FIX: TIMOUTEN, not TEXTEN */

    I2C1->CR1 |= I2C_CR1_PE; /* Enable peripheral */
}
/* ---- End of the article's code ---- */

#define PROBE_ADDR 0x4C  /* the article's STTS751 address; nothing answers on a bare board */

int main(void)
{
    clock_170mhz();
    SysTick_Config(170000000U / 1000U);

    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_I2C1EN;
    (void)RCC->APB1ENR1;

    /* PB6 = SCL, PB7 = SDA: AF4, open drain, pull-up, high speed */
    GPIOB->AFR[0]   = (GPIOB->AFR[0] & ~(0xFFU << 24)) | (0x44U << 24);
    GPIOB->OTYPER  |= (1U << 6) | (1U << 7);
    GPIOB->PUPDR    = (GPIOB->PUPDR & ~(0xFU << 12)) | (0x5U << 12);
    GPIOB->OSPEEDR |= (0xFU << 12);
    GPIOB->MODER    = (GPIOB->MODER & ~(0xFU << 12)) | (0xAU << 12);

    GPIOA->MODER = (GPIOA->MODER & ~(3U << (LED_PIN * 2))) | (1U << (LED_PIN * 2));

    i2c1_init();

    /* Write one byte, then a register read, to an address nobody answers. */
    uint8_t reg = 0x00, rx[2] = {0, 0};
    I2C_Master_Transmit(I2C1, PROBE_ADDR, &reg, 1, 20);
    /* EXAMPLE: the peripheral sends a STOP after a NACK; the article's NACK path leaves STOPF set */
    I2C1->ICR = I2C_ICR_STOPCF;
    I2C_Master_Read_Register(I2C1, PROBE_ADDR, 0x00, rx, 2, 20);
    I2C1->ICR = I2C_ICR_STOPCF;

    last_result = (nack_count >= 2) ? 1 : 0;

    for (;;) {
        if (last_result) {
            GPIOA->BSRR = 1U << LED_PIN;            /* NACK seen: LED on */
        } else {
            GPIOA->ODR ^= 1U << LED_PIN;            /* a device ACKed: fast blink */
            for (volatile uint32_t i = 0; i < 1000000; i++) {}
        }
    }
}
