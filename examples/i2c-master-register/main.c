/*
 * I2C master at register level: CCR/TRISE timing, write and read sequences, error handling,
 * LM75 temperature read (STM32F401, I2C1).
 * Article: https://blog.carrese.eu/articles/2026-06-03-stm32-i2c-master-register-level/
 *
 * The "Code from the article" blocks are the article's code: standard-mode timing, i2c_master_write(),
 * i2c_master_read(), wait_flag() and lm75_read_temp(). One change, marked "FIX": TRISE = 43 in
 * standard mode (rise time in cycles + 1; the article first wrote 42, corrected there since
 * 2026-12-10). The article does not show the initialisation, so i2c_init() here is glue:
 * GPIO (open drain, AF4), CR2.FREQ, CCR/TRISE written while PE = 0, then PE = 1.
 *
 * The article's i2c_master_write()/read() have no timeouts and would hang if the slave is
 * missing, so main() first probes the address with the article's wait_flag() and only then
 * calls lm75_read_temp().
 *
 * Board: Black Pill (STM32F401) at 84 MHz, PCLK1 = 42 MHz (common/blackpill_clock.h).
 * Wiring: LM75 (address 0x48, A0..A2 to GND) SCL -> PB6, SDA -> PB7, 3.3 V, GND. The internal
 * pull-ups are enabled as a convenience; a real bus needs external ones (e.g. 4.7 kOhm).
 * Result: debugger `temperature_c`; LED (PC13) on = sensor answered, fast blink = no ACK from 0x48.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_clock.h"
#include "blackpill_led.h"

/* micros() for wait_flag(): DWT cycle counter at 84 MHz. */
static void micros_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}
static uint32_t micros(void) { return DWT->CYCCNT / (BLACKPILL_HCLK_HZ / 1000000u); }

/* ---- Code from the article ---- */
static void i2c_set_timing_100khz(void)
{
    // PCLK1 = 42 MHz, Target SCL = 100 kHz
    // CCR = PCLK1 / (2 * target_SCL) = 42e6 / (2 * 100e3) = 210
    // TRISE = maximum rise time in PCLK1 cycles
    // I2C spec: max rise = 1000 ns → 1000e-9 * 42e6 = 42 cycles, TRISE = cycles + 1 = 43
    I2C1->CCR  = 210;        // Standard mode, 100 kHz
    I2C1->TRISE = 43;        // FIX: 43 (the article first wrote 42; TRISE = cycles + 1, RM0368)
}

void i2c_master_write(uint8_t slave_addr, uint8_t *data, int len) {
    // 1. Generate START condition
    I2C1->CR1 |= I2C_CR1_START;

    // 2. Wait for SB (Start Bit) event
    while (!(I2C1->SR1 & I2C_SR1_SB));

    // 3. Send slave address (7-bit, left-aligned, write)
    I2C1->DR = slave_addr << 1;  // LSB = 0 for write

    // 4. Wait for ADDR flag, then clear by reading SR2
    while (!(I2C1->SR1 & I2C_SR1_ADDR));
    (void)I2C1->SR2;  // <- CRITICAL: clears ADDR flag

    // 5. Transmit data bytes
    for (int i = 0; i < len; i++) {
        while (!(I2C1->SR1 & I2C_SR1_TXE));  // Wait for TXE
        I2C1->DR = data[i];
    }

    // 6. Wait for last byte to actually shift out (BTF)
    while (!(I2C1->SR1 & I2C_SR1_BTF));

    // 7. Generate STOP condition
    I2C1->CR1 |= I2C_CR1_STOP;
}

void i2c_master_read(uint8_t slave_addr, uint8_t *buf, int len) {
    // 1. Generate START
    I2C1->CR1 |= I2C_CR1_START;
    while (!(I2C1->SR1 & I2C_SR1_SB));

    // 2. Send slave address (7-bit, read - LSB = 1)
    I2C1->DR = (slave_addr << 1) | 0x01;

    // 3. Wait for ADDR, clear by reading SR2
    while (!(I2C1->SR1 & I2C_SR1_ADDR));
    (void)I2C1->SR2;

    // 4. Receive bytes
    for (int i = 0; i < len; i++) {
        if (i == len - 1) {
            // Disable ACK before receiving last byte
            I2C1->CR1 &= ~I2C_CR1_ACK;
        }
        // On BTF for all bytes except last
        while (!(I2C1->SR1 & I2C_SR1_RXNE));
        buf[i] = I2C1->DR;
    }

    // 5. Generate STOP (after RXNE for last byte)
    I2C1->CR1 |= I2C_CR1_STOP;

    // 6. Re-enable ACK for next transfer
    I2C1->CR1 |= I2C_CR1_ACK;
}

static int wait_flag(volatile uint32_t *sr, uint32_t mask, uint32_t timeout_us) {
    uint32_t start = micros();  // Or DWT->CYCCNT on Cortex-M
    while (!(*sr & mask)) {
        if (*sr & (I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO)) {
            return -1;  // Error during wait
        }
        if ((micros() - start) > timeout_us) {
            return -2;  // Timeout
        }
    }
    return 0;  // OK
}

#define LM75_ADDR  0x48
#define LM75_TEMP  0x00  // Temperature register pointer

float lm75_read_temp(void) {
    uint8_t cmd = LM75_TEMP;
    uint8_t raw[2];

    // Write pointer byte
    i2c_master_write(LM75_ADDR, &cmd, 1);

    // Read 2 bytes (temperature)
    i2c_master_read(LM75_ADDR, raw, 2);

    // Convert: 11-bit signed value, 0.125 C per LSB
    int16_t temp = (raw[0] << 8) | raw[1];
    temp >>= 5;  // Right-align 11-bit value
    if (temp & 0x0400) {
        temp |= 0xF800;  // Sign extend
    }
    return temp * 0.125f;
}
/* ---- End of the article's code ---- */

/* Glue: I2C1 on PB6 (SCL) / PB7 (SDA), AF4, open drain. */
static void i2c_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
    (void)RCC->APB1ENR;

    GPIOB->OTYPER |= GPIO_OTYPER_OT6 | GPIO_OTYPER_OT7;
    GPIOB->PUPDR   = (GPIOB->PUPDR & ~(GPIO_PUPDR_PUPD6 | GPIO_PUPDR_PUPD7))
                   | GPIO_PUPDR_PUPD6_0 | GPIO_PUPDR_PUPD7_0;
    GPIOB->OSPEEDR |= GPIO_OSPEEDR_OSPEED6 | GPIO_OSPEEDR_OSPEED7;
    GPIOB->AFR[0]  = (GPIOB->AFR[0] & ~((0xFu << 24) | (0xFu << 28))) | (4u << 24) | (4u << 28);
    GPIOB->MODER   = (GPIOB->MODER & ~(GPIO_MODER_MODER6 | GPIO_MODER_MODER7))
                   | GPIO_MODER_MODER6_1 | GPIO_MODER_MODER7_1;

    I2C1->CR1 = I2C_CR1_SWRST;  I2C1->CR1 = 0;       /* known state, PE = 0 */
    I2C1->CR2 = BLACKPILL_PCLK1_HZ / 1000000u;       /* FREQ = 42 (MHz) */
    i2c_set_timing_100khz();                         /* CCR and TRISE need PE = 0 */
    I2C1->CR1 = I2C_CR1_PE | I2C_CR1_ACK;
}

/* Address probe with the article's wait_flag(): 0 if the slave ACKs. */
static int i2c_probe(uint8_t addr)
{
    int rc;
    I2C1->CR1 |= I2C_CR1_START;
    if ((rc = wait_flag(&I2C1->SR1, I2C_SR1_SB, 5000)) == 0) {
        I2C1->DR = (uint8_t)(addr << 1);
        rc = wait_flag(&I2C1->SR1, I2C_SR1_ADDR, 5000);
        if (rc == 0) (void)I2C1->SR2;
    }
    I2C1->CR1 |= I2C_CR1_STOP;
    if (I2C1->SR1 & I2C_SR1_AF) I2C1->SR1 &= ~I2C_SR1_AF;   /* as in the article's AF handler */
    while (I2C1->CR1 & I2C_CR1_STOP) { }                    /* STOP bit self-clears */
    return rc;
}

volatile float temperature_c;

int main(void)
{
    blackpill_clock_84mhz();
    led_init();
    micros_init();
    i2c_init();

    if (i2c_probe(LM75_ADDR) != 0) {
        for (;;) { led_on(); delay_ms(60); led_off(); delay_ms(60); }
    }
    for (;;) {
        temperature_c = lm75_read_temp();
        led_on();
        for (volatile uint32_t i = 0; i < 4000000u; i++) { }   /* ~0.3 s at 84 MHz */
    }
}
