/*
 * STM32H743: ADC1 scan of 4 channels, continuous, circular DMA1 Stream 0 into D2 SRAM.
 * Article: https://blog.carrese.eu/articles/2026-06-08-stm32-adc-dma-scan/
 *
 * Board: Nucleo-H743ZI (64 MHz HSI after reset, no clock setup, caches off).
 * Inputs: ADC1 channels 5, 6, 7, 8 = PB1, PF12, PA7, PC5, 0..3.3 V (e.g. PB1 to 3V3, PF12 to GND).
 * Result: LD1 green (PB0) = the DMA wrapped the 256-sample buffer many times with no DMA error and
 *         no ADC overrun; LD3 red (PB14) = timeout or error. Debugger: adc_buffer[] (16-bit
 *         raw values, channel order 5,6,7,8,5,...), latest[4], tc_count.
 */
#include <stdint.h>
#include "stm32h7xx.h"

static void delay_us(uint32_t us)
{
    for (volatile uint32_t i = 0; i < us * 16u; i++) { }   /* >= 1 us per count at 64 MHz */
}

/* ---- Code from the article ---- */
/* FIX: the buffer lives in D2 SRAM (section .sram in h743-adc.ld) */
__attribute__((section(".sram")))
uint16_t adc_buffer[256];  /* 256 samples x 16-bit */

static void adc_init(void)
{
    /* 1. Enable ADC interface clock */
    RCC->AHB1ENR |= RCC_AHB1ENR_ADC12EN;
    /* FIX: ADC kernel clock = per_ck (HSI 64 MHz), /8 = 8 MHz (the reset default, PLL2, is off) */
    RCC->D3CCIPR = (RCC->D3CCIPR & ~RCC_D3CCIPR_ADCSEL) | RCC_D3CCIPR_ADCSEL_1;
    ADC12_COMMON->CCR = ADC_CCR_PRESC_2;

    /* 2. Wait for ADC ready, then calibrate */
    ADC1->CR &= ~ADC_CR_DEEPPWD;        /* FIX: leave deep power-down (set after reset) */
    ADC1->CR |= ADC_CR_ADVREGEN;        /* Enable voltage regulator */
    delay_us(20);                       /* regulator start-up (the article loops 10000 times) */

    ADC1->CR |= ADC_CR_ADCAL;           /* Start calibration */
    while (ADC1->CR & ADC_CR_ADCAL) { } /* Wait for completion */

    /* 3. Set resolution and scan mode */
    ADC1->CFGR = ADC_CFGR_CONT          /* Continuous conversion */
               | ADC_CFGR_DMNGT;        /* FIX: DMA circular mode (DMNGT = 11) */

    /* 4. Set scan sequence length (4 channels) and 5. the channels */
    ADC1->SQR1 = (4 - 1) << ADC_SQR1_L_Pos;
    ADC1->SQR1 |= 5 << ADC_SQR1_SQ1_Pos;
    ADC1->SQR1 |= 6 << ADC_SQR1_SQ2_Pos;
    ADC1->SQR1 |= 7 << ADC_SQR1_SQ3_Pos;
    ADC1->SQR1 |= 8 << ADC_SQR1_SQ4_Pos;

    /* 6. Set sampling time: FIX: channels 5..8 are SMP5..SMP8, and 100b is 32.5 cycles */
    ADC1->SMPR1 |= ADC_SMPR1_SMP5_2 | ADC_SMPR1_SMP6_2
                 | ADC_SMPR1_SMP7_2 | ADC_SMPR1_SMP8_2;
    /* FIX: channels used must also be enabled in PCSEL (H7 only) */
    ADC1->PCSEL = (1U << 5) | (1U << 6) | (1U << 7) | (1U << 8);

    /* 7. Enable ADC */
    ADC1->CR |= ADC_CR_ADEN;
    while (!(ADC1->ISR & ADC_ISR_ADRDY)) { }   /* Wait for ready */
}

static void dma_init(void)
{
    /* FIX: clocks of DMA1 and of the D2 SRAM banks (off after reset) */
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
    RCC->AHB2ENR |= RCC_AHB2ENR_D2SRAM1EN | RCC_AHB2ENR_D2SRAM2EN | RCC_AHB2ENR_D2SRAM3EN;
    (void)RCC->AHB2ENR;

    /* Configure DMA1 Stream 0 for ADC1 */
    DMA1_Stream0->PAR = (uint32_t)&ADC1->DR;     /* Peripheral address */
    DMA1_Stream0->M0AR = (uint32_t)adc_buffer;   /* Memory address (SRAM!) */
    DMA1_Stream0->NDTR = 256;                    /* Number of data items */

    DMAMUX1_Channel0->CCR = 9;                   /* FIX: request 9 = adc1_dma (no CHSEL on H7) */
    DMA1_Stream0->CR = DMA_SxCR_MSIZE_0          /* Memory size: 16-bit */
                     | DMA_SxCR_PSIZE_0          /* Peripheral size: 16-bit */
                     | DMA_SxCR_MINC             /* Increment memory */
                     | DMA_SxCR_CIRC             /* Circular mode */
                     /* FIX: DIR = 00 is peripheral-to-memory (DIR_0 was memory-to-peripheral) */
                     | DMA_SxCR_EN;              /* Enable stream */

    /* Enable DMA interrupt (optional) */
    DMA1_Stream0->CR |= DMA_SxCR_TCIE;           /* Transfer complete interrupt */
    NVIC_EnableIRQ(DMA1_Stream0_IRQn);
}
/* ---- End of the article's code ---- */

volatile uint32_t tc_count, dma_errors;
volatile uint16_t latest[4];

void DMA1_Stream0_IRQHandler(void)
{
    uint32_t isr = DMA1->LISR;
    if (isr & DMA_LISR_TEIF0) { DMA1->LIFCR = DMA_LIFCR_CTEIF0; dma_errors++; }
    if (isr & DMA_LISR_TCIF0) { DMA1->LIFCR = DMA_LIFCR_CTCIF0; tc_count++; }
}

static void pins_init(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN | RCC_AHB4ENR_GPIOBEN | RCC_AHB4ENR_GPIOCEN
                  | RCC_AHB4ENR_GPIOFEN;
    (void)RCC->AHB4ENR;
    GPIOB->MODER |= GPIO_MODER_MODE1;            /* PB1  = ADC1_INP5, analog */
    GPIOF->MODER |= GPIO_MODER_MODE12;           /* PF12 = ADC1_INP6 */
    GPIOA->MODER |= GPIO_MODER_MODE7;            /* PA7  = ADC1_INP7 */
    GPIOC->MODER |= GPIO_MODER_MODE5;            /* PC5  = ADC1_INP8 */
    /* LD1 PB0 and LD3 PB14 as outputs */
    GPIOB->MODER = (GPIOB->MODER & ~(GPIO_MODER_MODE0 | GPIO_MODER_MODE14))
                 | GPIO_MODER_MODE0_0 | GPIO_MODER_MODE14_0;
}

int main(void)
{
    pins_init();
    adc_init();
    dma_init();

    ADC1->CR |= ADC_CR_ADSTART;      /* Start ADC conversion */

    /* 41 ADC cycles at 8 MHz = ~5 us per sample: a wrap about every 1.3 ms */
    uint32_t guard = 20000000u;
    while (tc_count < 100u && guard--) {
        for (int i = 0; i < 4; i++) latest[i] = adc_buffer[i];
    }

    int ok = tc_count >= 100u && dma_errors == 0u && !(ADC1->ISR & ADC_ISR_OVR);
    GPIOB->BSRR = ok ? GPIO_BSRR_BS0 : GPIO_BSRR_BS14;
    for (;;) { __WFI(); }
}
