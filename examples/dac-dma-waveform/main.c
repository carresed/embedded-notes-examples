/*
 * DAC channel 1 driven by TIM6 TRGO and circular DMA: a 256-point sine at 48 kS/s (STM32F407).
 * Article: https://blog.carrese.eu/articles/2026-06-19-stm32-dac-timer-trigger-dma-waveform/
 *
 * The "Code from the article" block is Steps 1-5 (clocks, TIM6, DAC trigger, DMA1 Stream 5
 * channel 7, sine table). Changes are marked "FIX:" (the article now has them), glue "BOARD:".
 * DAC_DUAL (not defined by default) switches to the article's dual-channel variant (PA5 as well,
 * one 32-bit DMA transfer per trigger to DHR12LD) with the corrected configuration.
 *
 * Board: STM32F4-Discovery (F407, 168 MHz from the 8 MHz HSE, common/f4discovery.h), so the
 * APB1 timers run at 84 MHz as the article assumes. The DAC output is on PA4 (PA5 in dual mode).
 *
 * Result: scope on PA4: 187.5 Hz sine (48 kHz / 256), 0..3.3 V. Without a scope: the self test
 * samples DAC->DOR1 for 12 ms (more than two periods) and checks the swing; `self_test_ok` = 1 in
 * the debugger and the green LED (PD12) on. The red LED (PD14) on means failure (`fail_mask`).
 */
#include <stdint.h>
#include <math.h>
#include "stm32f4xx.h"
#include "f4discovery.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define WAVEFORM_SIZE 256
#ifdef DAC_DUAL
typedef struct {
    uint16_t ch1;  // left-aligned 12-bit, DAC1
    uint16_t ch2;  // left-aligned 12-bit, DAC2
} __attribute__((packed)) dual_dac_t;
/* FIX: a word-sized DMA transfer needs a 4-byte aligned buffer (a packed struct has alignment 1) */
static dual_dac_t dual_buf[WAVEFORM_SIZE] __attribute__((aligned(4)));
#endif

/* ---- Code from the article ---- */
static uint16_t waveform[WAVEFORM_SIZE];  // pre-computed sine table

static void dac_wave_init(void)
{
    // ===== Step 1 — Clock gating
    RCC->APB1ENR |= RCC_APB1ENR_DACEN | RCC_APB1ENR_TIM6EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
    // DAC output pin: PA4, analogue mode
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    GPIOA->MODER |= (3 << 8);  // PA4 = analog mode
#ifdef DAC_DUAL
    GPIOA->MODER |= (3 << 10); // PA5 = analog mode
#endif

    // ===== Step 2 — Timer configuration (TIM6)
    // Desired sample rate: 48 kHz (audio-friendly)
    // APB1 timer clock: 84 MHz
    // TIM6 update frequency = 84 MHz / (PSC+1) / (ARR+1)
    TIM6->PSC = 0;                // prescaler = 1
    TIM6->ARR = (84000000 / 48000) - 1;  // auto-reload for 48 kHz
    TIM6->CR2 |= TIM_CR2_MMS_1;  // Master mode: update event on TRGO
    TIM6->CR1 |= TIM_CR1_CEN;    // start timer

    // ===== Step 3 — DAC trigger configuration
    DAC->CR = 0;  // start from known state
    // TSEL1 = 000 (TIM6 TRGO), TEN1 = 1 (enable trigger),
    // DMAEN1 = 1 (enable DMA request), EN1 = 1 (enable DAC)
    // FIX: the article had "DAC_CR_TSEL1_0 << 0", which is TSEL1 = 001 = TIM8 TRGO
    DAC->CR = (0u << DAC_CR_TSEL1_Pos)  // TSEL1 = 000 → TIM6 TRGO
            | DAC_CR_TEN1             // timer trigger enable
            | DAC_CR_DMAEN1           // DMA request enable
            | DAC_CR_EN1;             // DAC channel 1 enable
#ifdef DAC_DUAL
    /* Dual mode: channel 2 uses the same trigger; only DMAEN1 is set (one request per trigger). */
    DAC->CR |= (0u << DAC_CR_TSEL2_Pos) | DAC_CR_TEN2 | DAC_CR_EN2;
#endif
    /* BOARD: DAC wake-up time (t_WAKEUP <= 10 us in the F407 datasheet), 1 us timer set up here. */
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    TIM2->PSC = 84 - 1;                 // 1 MHz
    TIM2->ARR = 0xFFFFFFFFu;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;
    while (TIM2->CNT < 15) { }

    // ===== Step 4 — DMA configuration (circular mode)
    // DMA1 Stream 5, channel 7 (DAC1 mapping on F407)
    DMA1_Stream5->CR = 0;  // disable during configuration
    while (DMA1_Stream5->CR & DMA_SxCR_EN);
    // FIX: DAC data is left-aligned in the table, so the target is DHR12L1 (DHR12R1 is right-aligned)
#ifdef DAC_DUAL
    DMA1_Stream5->PAR = (uint32_t)&DAC->DHR12LD;     // dual left-aligned register
    DMA1_Stream5->M0AR = (uint32_t)dual_buf;
#else
    DMA1_Stream5->PAR = (uint32_t)&DAC->DHR12L1;
    DMA1_Stream5->M0AR = (uint32_t)waveform;
#endif
    DMA1_Stream5->NDTR = WAVEFORM_SIZE;
    // FIX: DMA_FCR_DMDIS does not exist (DMA_SxFCR_DMDIS) and DMDIS = 1 would disable direct mode;
    // FCR = 0 is direct mode, no FIFO
    DMA1_Stream5->FCR = 0;
#ifdef DAC_DUAL
    // FIX: dual mode moves one 32-bit word per trigger (MSIZE = PSIZE = 10)
    DMA1_Stream5->CR = DMA_SxCR_CHSEL_2 | DMA_SxCR_CHSEL_1 | DMA_SxCR_CHSEL_0  // channel 7
                     | DMA_SxCR_MSIZE_1 | DMA_SxCR_PSIZE_1
#else
    DMA1_Stream5->CR = DMA_SxCR_CHSEL_2 | DMA_SxCR_CHSEL_1 | DMA_SxCR_CHSEL_0  // channel 7
                     | DMA_SxCR_MSIZE_0   // memory size = 16-bit
                     | DMA_SxCR_PSIZE_0   // peripheral size = 16-bit
#endif
                     | DMA_SxCR_MINC      // memory increment on
                     | DMA_SxCR_CIRC      // circular mode
                     | DMA_SxCR_DIR_0     // memory-to-peripheral
                     | DMA_SxCR_EN;       // enable DMA
}

static void sine_table_init(void)
{
    // ===== Step 5 — Compute the sine wave table
    for (int i = 0; i < WAVEFORM_SIZE; i++) {
        float sample = sinf(2.0f * M_PI * i / WAVEFORM_SIZE);
        // Map [-1.0, 1.0] to [0, 4095], left-align in uint16
        uint32_t val = (uint32_t)((sample + 1.0f) * 2047.5f);
        if (val > 4095) val = 4095;
        waveform[i] = (uint16_t)(val << 4);  // left-aligned 12-bit
#ifdef DAC_DUAL
        float c = cosf(2.0f * M_PI * i / WAVEFORM_SIZE);
        uint32_t vc = (uint32_t)((c + 1.0f) * 2047.5f);
        if (vc > 4095) vc = 4095;
        dual_buf[i].ch1 = (uint16_t)(val << 4);
        dual_buf[i].ch2 = (uint16_t)(vc << 4);   // quadrature output
#endif
    }
}
/* ---- End of the article's code ---- */

volatile uint32_t self_test_ok;
volatile uint32_t fail_mask;
volatile uint32_t dor_min = 0xFFFF, dor_max;
volatile uint32_t dor2_min = 0xFFFF, dor2_max;

int main(void)
{
    f4disco_clock_168mhz();
    f4disco_leds_init();

    /* BOARD: the article computes the table after enabling the DMA, which would send zeros first;
     * here it is filled before the DMA starts. */
    sine_table_init();
    dac_wave_init();

    /* Self test: watch DOR1 (the value the DAC is driving) over 12 ms, > 2 periods of 5.33 ms. */
    uint32_t t0 = TIM2->CNT;
    while (TIM2->CNT - t0 < 12000) {
        uint32_t d = DAC->DOR1 & 0xFFF;
        if (d < dor_min) dor_min = d;
        if (d > dor_max) dor_max = d;
#ifdef DAC_DUAL
        uint32_t d2 = DAC->DOR2 & 0xFFF;
        if (d2 < dor2_min) dor2_min = d2;
        if (d2 > dor2_max) dor2_max = d2;
#endif
    }
    if (dor_min > 100 || dor_max < 3995) fail_mask |= 1u << 0;     /* full swing on channel 1 */
#ifdef DAC_DUAL
    if (dor2_min > 100 || dor2_max < 3995) fail_mask |= 1u << 1;   /* and on channel 2 */
#endif
    if (!(DMA1->HISR & DMA_HISR_TCIF5)) fail_mask |= 1u << 2;      /* the DMA wrapped around at least once */

    self_test_ok = (fail_mask == 0);
    f4disco_led_on(self_test_ok ? F4DISCO_LED_GREEN : F4DISCO_LED_RED);
    for (;;) { }
}
