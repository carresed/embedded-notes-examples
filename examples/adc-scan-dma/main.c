/*
 * ADC scan + DMA at register level: 4 channels (PA0..PA3), continuous conversion, circular DMA
 * into a 256-sample buffer, per-frame processing (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-06-06-stm32-adc-scan-dma-continuous-conversion/
 *
 * Everything between the "Code from the article" markers is the article's code, in its
 * corrected form (2026-12-10). The original differed in these points, all marked "FIX" and
 * explained in the README: it called a calibration that the F4 ADC does not have (ADC_CR2_CAL
 * does not exist), selected ADCPRE = 2 (/6) for "/4", did not set DDS, selected DMA channel 1
 * instead of 0, wrote DMDIS (a CR bit name) into FCR, read a non-existent stream SR register in the
 * handler, never enabled the DMA interrupt in the NVIC and had a misplaced "~" in the PUPDR mask.
 * main() adds the clock, calls adc_gpio_init()/adc_init(), and publishes the results of
 * process_adc_frame() in a global structure (the article's version only computes locals).
 *
 * Board: Black Pill (STM32F401) at 84 MHz (APB2 = 84 MHz, ADC clock = 21 MHz).
 * Inputs: PA0..PA3 (ADC1_IN0..IN3), 0..3.3 V. Wire e.g. PA0 to 3V3, PA1 to GND, PA2 and PA3 to
 * a potentiometer or leave them open (floating inputs read noise).
 * Result: debugger `frame` (average of the 64 samples per channel of the last frame, raw 0..4095),
 * `sample_count` increases by 256 every ~330 us. The LED (PC13) toggles once per second.
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "blackpill_clock.h"
#include "blackpill_led.h"

/* Glue: results of the last frame, filled by process_adc_frame(). */
static volatile struct { uint16_t avg[4]; uint16_t min_ch0, max_ch0; float vbat; } frame;

/* ---- Code from the article ---- */

void adc_power_on(void)
{
    // Power on the ADC (ADON bit)
    ADC1->CR2 |= ADC_CR2_ADON;
    // Wait for t_STAB (~3 µs); 200 iterations is a generous margin
    for (volatile int i = 0; i < 200; i++);
}

#define ADC_BUF_LEN  256
static volatile uint16_t adc_buf[ADC_BUF_LEN];  // DMA writes here
static volatile uint32_t sample_count = 0;       // incremented by ADC ISR

static void adc_gpio_init(void)
{
    // PA0..PA3 = analog input
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    GPIOA->MODER |= (3 << (0*2)) | (3 << (1*2)) | (3 << (2*2)) | (3 << (3*2));
    GPIOA->PUPDR &= ~((3 << (0*2)) | (3 << (1*2)) | (3 << (2*2)) | (3 << (3*2)));
}

static void adc_init(void)
{
    // 1. Enable ADC1 and DMA2 clocks
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;
    __DSB();

    // 2. ADC common register: prescaler = /4 → 21 MHz ADC clock
    ADC->CCR = (1 << ADC_CCR_ADCPRE_Pos);   // ADCPRE = 01: /4

    // 3. Power on the ADC (the F4 has no calibration)
    adc_power_on();

    // 4. SCAN + CONT + DMA + DDS
    //    SCAN=1 (scan mode), EOCIE=0 (we use DMA), RES=0 (12-bit)
    ADC1->CR1 = ADC_CR1_SCAN;
    //    CONT=1 (continuous), DMA=1 (DMA requests), DDS=1 (keep requesting in circular mode)
    ADC1->CR2 = ADC_CR2_ADON | ADC_CR2_CONT | ADC_CR2_DMA | ADC_CR2_DDS;

    // 5. Sampling time: 15 cycles on channels 0..3
    // SMP0..3 = 001 = 15 cycles
    ADC1->SMPR2 = (1 << (0*3)) | (1 << (1*3)) | (1 << (2*3)) | (1 << (3*3));

    // 6. Sequence: 4 channels (L=3 → 4 channels)
    ADC1->SQR1 = (3 << ADC_SQR1_L_Pos);                     // 4 channels total
    ADC1->SQR3 = (0 << ADC_SQR3_SQ1_Pos)                    // SQ1 = ch0
                | (1 << ADC_SQR3_SQ2_Pos)                    // SQ2 = ch1
                | (2 << ADC_SQR3_SQ3_Pos)                    // SQ3 = ch2
                | (3 << ADC_SQR3_SQ4_Pos);                   // SQ4 = ch3

    // 7. DMA2 stream 0, channel 0 → ADC1 (see DMA request mapping table)
    DMA2_Stream0->PAR = (uint32_t)&ADC1->DR;                 // source = ADC DR
    DMA2_Stream0->M0AR = (uint32_t)adc_buf;                  // destination
    DMA2_Stream0->NDTR = ADC_BUF_LEN;                         // number of transfers
    DMA2_Stream0->CR = (0 << DMA_SxCR_CHSEL_Pos)           // channel select = 0
                     | DMA_SxCR_MSIZE_0                     // memory 16-bit
                     | DMA_SxCR_PSIZE_0                     // peripheral 16-bit
                     | DMA_SxCR_MINC                        // increment memory
                     | DMA_SxCR_CIRC                        // circular mode
                     | DMA_SxCR_TCIE;                       // interrupt on completion
    DMA2_Stream0->FCR = 0;                                  // direct mode (DMDIS = 0, no FIFO)

    NVIC_EnableIRQ(DMA2_Stream0_IRQn);                      // for the TCIE interrupt

    // 8. Enable DMA stream, then start (the ADC is on since step 4, t_STAB has elapsed)
    DMA2_Stream0->CR |= DMA_SxCR_EN;
    ADC1->CR2 |= ADC_CR2_SWSTART;                            // first software trigger
}

void DMA2_Stream0_IRQHandler(void)
{
    if (DMA2->LISR & DMA_LISR_TCIF0) {
        DMA2->LIFCR = DMA_LIFCR_CTCIF0;
        sample_count += ADC_BUF_LEN;                         // one full buffer collected
    }
}

// Called from main loop when sample_count advances
void process_adc_frame(void)
{
    // adc_buf contains the latest 256 samples in scan order:
    //   [ch0_0, ch1_0, ch2_0, ch3_0, ch0_1, ch1_1, ...]
    // 64 samples per channel in each frame (256 / 4 = 64)

    uint32_t sum_ch0 = 0, sum_ch1 = 0, sum_ch2 = 0, sum_ch3 = 0;
    uint16_t min_ch0 = 0xFFFF, max_ch0 = 0;

    for (int i = 0; i < ADC_BUF_LEN; i += 4) {
        uint16_t v0 = adc_buf[i + 0] & 0x0FFF;  // right-aligned
        uint16_t v1 = adc_buf[i + 1] & 0x0FFF;
        uint16_t v2 = adc_buf[i + 2] & 0x0FFF;
        uint16_t v3 = adc_buf[i + 3] & 0x0FFF;

        sum_ch0 += v0;
        sum_ch1 += v1;
        sum_ch2 += v2;
        sum_ch3 += v3;

        if (v0 < min_ch0) min_ch0 = v0;
        if (v0 > max_ch0) max_ch0 = v0;
    }

    uint16_t avg_ch0 = sum_ch0 / 64;

    // Convert to physical units
    float vbat = avg_ch0 * 3.3f / 4096.0f * 3.0f;    // ×3 for divider
    float temp_raw = (float)sum_ch1 / 64.0f;
    // ... NTC lookup table or Steinhart-Hart equation
    /* Glue (not in the article): publish the results (the article's version only computes locals). */
    frame.avg[0] = avg_ch0;
    frame.avg[1] = (uint16_t)(temp_raw + 0.5f);
    frame.avg[2] = (uint16_t)(sum_ch2 / 64);
    frame.avg[3] = (uint16_t)(sum_ch3 / 64);
    frame.min_ch0 = min_ch0;
    frame.max_ch0 = max_ch0;
    frame.vbat = vbat;
}
/* ---- End of the article's code ---- */

int main(void)
{
    blackpill_clock_84mhz();
    led_init();
    adc_gpio_init();
    adc_init();

    uint32_t seen = 0, frames = 0;
    for (;;) {
        if (sample_count != seen) {            /* a full buffer was collected */
            seen = sample_count;
            process_adc_frame();
            if (++frames % 3000 == 0) GPIOC->ODR ^= GPIO_ODR_OD13;   /* about every second */
        }
    }
}
