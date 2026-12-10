/*
 * STM32F1/F4 I2C BUSY flag stuck high: errata workaround, SWRST and 9-clock bus recovery
 * (STM32F401, HAL).
 * Article: https://blog.carrese.eu/articles/2026-12-10-stm32-i2c-busy-flag-stuck-bus-recovery/
 *
 * i2c1_bus_recover() and i2c_write_retry() are the code from the article. main() recovers the
 * bus before HAL_I2C_Init(), as the article recommends, then writes one byte to a slave every
 * second through i2c_write_retry(), which runs the recovery again if a transfer ends in
 * HAL_BUSY or HAL_TIMEOUT.
 *
 * Board: Black Pill (STM32F401), 16 MHz HSI, I2C1 on PB6 (SCL) / PB7 (SDA) at 100 kHz.
 * Wiring: any I2C slave with pull-ups (most breakout boards have them). Set its 7-bit address
 * in I2C_SLAVE_ADDR below (0x3C = SSD1306 OLED; writing 0x00 to most devices is harmless).
 * LED on PC13, once per second:
 *   1 blink  = write acknowledged
 *   2 blinks = no acknowledge (wrong address or no device): the bus itself is fine
 *   3 blinks = HAL_BUSY/HAL_TIMEOUT even after the recovery
 *   steady on at start-up = the recovery could not release the bus (a line still held low)
 * To see the recovery work: hold SDA to GND with a wire, reset, release it: the next write goes
 * through.
 */
#include <stdbool.h>
#include "stm32f4xx_hal.h"

#ifndef I2C_SLAVE_ADDR
#define I2C_SLAVE_ADDR 0x3Cu          /* 7-bit address */
#endif

I2C_HandleTypeDef hi2c1;

/* ---- Code from the article ---- */
#define I2C_PORT   GPIOB
#define I2C_SCL    GPIO_PIN_6
#define I2C_SDA    GPIO_PIN_7

static void delay_5us(void)
{
    const uint32_t ticks = (SystemCoreClock / 1000000U) * 5U;
    const uint32_t t0 = DWT->CYCCNT;
    while ((DWT->CYCCNT - t0) < ticks) { }
}

static inline bool line_high(uint16_t pin)
{
    return HAL_GPIO_ReadPin(I2C_PORT, pin) == GPIO_PIN_SET;
}

/* Call BEFORE HAL_I2C_Init(). Leaves I2C1 disabled and in reset-released state. */
bool i2c1_bus_recover(void)
{
    GPIO_InitTypeDef g = {0};

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL        |= DWT_CTRL_CYCCNTENA_Msk;

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();

    I2C1->CR1 &= ~I2C_CR1_PE;                    /* step 1: peripheral off */

    /* Release lines first, then switch to open-drain output (no glitch). */
    HAL_GPIO_WritePin(I2C_PORT, I2C_SCL | I2C_SDA, GPIO_PIN_SET);
    g.Pin   = I2C_SCL | I2C_SDA;
    g.Mode  = GPIO_MODE_OUTPUT_OD;
    g.Pull  = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(I2C_PORT, &g);
    delay_5us();

    /* Root cause 1: let a confused slave finish its byte (max 9 clocks). */
    for (int i = 0; i < 9 && !line_high(I2C_SDA); i++) {
        HAL_GPIO_WritePin(I2C_PORT, I2C_SCL, GPIO_PIN_RESET); delay_5us();
        HAL_GPIO_WritePin(I2C_PORT, I2C_SCL, GPIO_PIN_SET);   delay_5us();
    }

    /* Root cause 2: force a transition on both lines (ES022 2.8.7 idea),
       ending with a STOP-like edge: SDA low, SCL high, SDA high. */
    HAL_GPIO_WritePin(I2C_PORT, I2C_SDA, GPIO_PIN_RESET); delay_5us();
    HAL_GPIO_WritePin(I2C_PORT, I2C_SCL, GPIO_PIN_RESET); delay_5us();
    HAL_GPIO_WritePin(I2C_PORT, I2C_SCL, GPIO_PIN_SET);   delay_5us();
    HAL_GPIO_WritePin(I2C_PORT, I2C_SDA, GPIO_PIN_SET);   delay_5us();

    bool free_bus = line_high(I2C_SCL) && line_high(I2C_SDA);

    /* Back to the I2C alternate function. */
    g.Mode      = GPIO_MODE_AF_OD;
    g.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(I2C_PORT, &g);

    I2C1->CR1 |= I2C_CR1_SWRST;                  /* step 6: pulse SWRST */
    I2C1->CR1 &= ~I2C_CR1_SWRST;

    return free_bus;                              /* PE is re-enabled by HAL_I2C_Init() */
}

HAL_StatusTypeDef i2c_write_retry(uint16_t addr, uint8_t *buf, uint16_t len)
{
    HAL_StatusTypeDef st = HAL_I2C_Master_Transmit(&hi2c1, addr, buf, len, 50);
    if (st == HAL_BUSY || st == HAL_TIMEOUT) {
        HAL_I2C_DeInit(&hi2c1);
        (void)i2c1_bus_recover();
        if (HAL_I2C_Init(&hi2c1) == HAL_OK) {
            st = HAL_I2C_Master_Transmit(&hi2c1, addr, buf, len, 50);
        }
    }
    return st;
}

/* ---- Board glue ---- */
void SysTick_Handler(void) { HAL_IncTick(); }

/* Pins and clock for HAL_I2C_Init(); HAL_I2C_DeInit() calls the MspDeInit below. */
void HAL_I2C_MspInit(I2C_HandleTypeDef *h)
{
    if (h->Instance != I2C1) return;
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();
    g.Pin = I2C_SCL | I2C_SDA;
    g.Mode = GPIO_MODE_AF_OD;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    g.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(I2C_PORT, &g);
    __HAL_RCC_I2C1_CLK_ENABLE();
}

void HAL_I2C_MspDeInit(I2C_HandleTypeDef *h)
{
    if (h->Instance != I2C1) return;
    __HAL_RCC_I2C1_CLK_DISABLE();
}

static void led_init(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOC_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);      /* off (active low) */
    g.Pin = GPIO_PIN_13;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_Init(GPIOC, &g);
}

static void led_blinks(int n)
{
    while (n--) {
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET); HAL_Delay(120);
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);   HAL_Delay(180);
    }
}

int main(void)
{
    HAL_Init();
    led_init();

    if (!i2c1_bus_recover()) {
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);  /* bus still held low */
        HAL_Delay(2000);
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
    }

    hi2c1.Instance = I2C1;
    hi2c1.Init.ClockSpeed = 100000;
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&hi2c1);

    for (;;) {
        uint8_t byte = 0x00;
        HAL_StatusTypeDef st = i2c_write_retry(I2C_SLAVE_ADDR << 1, &byte, 1);
        if (st == HAL_OK) {
            led_blinks(1);
        } else if (st == HAL_ERROR) {
            led_blinks(2);                        /* NACK: address not answering */
        } else {
            led_blinks(3);                        /* BUSY/TIMEOUT after recovery */
        }
        HAL_Delay(1000);
    }
}
