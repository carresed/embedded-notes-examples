/*
 * ADC + DMA in circular mode, processed half by half with the HT/TC callbacks (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-05-29-stm32-dma-circular-double-buffer/
 *
 * The "Code from the article" block is the HAL pattern of "A minimal ADC double-buffer pattern"
 * (the cache-maintenance variant is for Cortex-M7 only and is not used on the F401).
 * The article leaves the ADC/DMA initialisation to CubeMX (`hadc1`), so it is written out here.
 *
 * Board: WeAct Black Pill STM32F401, 84 MHz (blackpill_clock.h), ADC clock 21 MHz (PCLK2 / 4).
 * BOARD: the article samples ADC_CHANNEL_0 (PA0), which would be floating on a bare board; the
 * example converts the internal VREFINT channel (ADC channel 17, ~1.21 V) instead, with the
 * 480-cycle sample time that channel needs (minimum 10 us in the datasheet). 492 cycles per
 * conversion = 42.7 kS/s, so one 64-sample half takes 1.5 ms.
 *
 * Test: the HT and TC callbacks must alternate strictly, every frame must hold plausible VREFINT
 * readings (VDDA 2.4..3.6 V), and the DMA NDTR counter seen from each callback must show that
 * the DMA is working on the *other* half (HT: NDTR <= 64, TC: NDTR > 64). After 400 callbacks
 * the LED on PC13 is on if everything held (`self_test_ok` = 1 in the debugger), and blinks
 * fast otherwise (`fail_mask` tells which check; `ht_count`, `tc_count`, `adc_frame[]`).
 */
#include <stdint.h>
#include <string.h>
#include "stm32f4xx.h"
#include "stm32f4xx_hal.h"
#include "blackpill_clock.h"
#include "blackpill_led.h"

ADC_HandleTypeDef hadc1;
static DMA_HandleTypeDef hdma_adc1;

volatile uint32_t self_test_ok, fail_mask;
volatile uint32_t ht_count, tc_count;
static volatile uint32_t last_event;   /* 0 = none yet, 1 = HT, 2 = TC */

/* BOARD: checks done from the callbacks (the article only copies the half) */
static void check_half(const uint16_t *half, int is_tc)
{
    uint32_t want = is_tc ? 2u : 1u;
    if (last_event == want) fail_mask |= 1u << 0;               /* HT/TC did not alternate */
    if (last_event == 0 && is_tc) fail_mask |= 1u << 1;         /* the first event must be HT */
    last_event = want;
    uint32_t ndtr = hdma_adc1.Instance->NDTR;
    if (is_tc ? (ndtr <= 64u) : (ndtr > 64u || ndtr == 0u)) fail_mask |= 1u << 2;
    for (int i = 0; i < 64; i++)
        /* VREFINT 1.21 V: raw 12-bit code 1.21/VDDA*4095 = 1376 (3.6 V) .. 2064 (2.4 V) */
        if (half[i] < 1300u || half[i] > 2200u) { fail_mask |= 1u << 3; break; }
}

/* ---- Code from the article ---- */
#define ADC_FRAME_SAMPLES  64
#define ADC_BUF_SIZE       (ADC_FRAME_SAMPLES * 2)

static uint16_t adc_buf[ADC_BUF_SIZE];
static volatile uint8_t adc_frame_ready; /* 0=none, 1=first half, 2=second half */

static uint16_t adc_frame[ADC_FRAME_SAMPLES];

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        memcpy(adc_frame, &adc_buf[0],
               ADC_FRAME_SAMPLES * sizeof(uint16_t));
        adc_frame_ready = 1;
        ht_count++; check_half(adc_frame, 0);   /* BOARD: self test */
    }
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        memcpy(adc_frame, &adc_buf[ADC_FRAME_SAMPLES],
               ADC_FRAME_SAMPLES * sizeof(uint16_t));
        adc_frame_ready = 2;
        tc_count++; check_half(adc_frame, 1);   /* BOARD: self test */
    }
}

void adc_dma_init(void)
{
    __HAL_RCC_DMA2_CLK_ENABLE();

    ADC_ChannelConfTypeDef sConfig = {0};
    sConfig.Channel = ADC_CHANNEL_VREFINT;      /* BOARD: article: ADC_CHANNEL_0 (PA0) */
    sConfig.Rank = 1;
    sConfig.SamplingTime = ADC_SAMPLETIME_480CYCLES;   /* BOARD: article: 3 cycles, too short for VREFINT */
    HAL_ADC_ConfigChannel(&hadc1, &sConfig);

    HAL_ADC_Start_DMA(&hadc1,
        (uint32_t *)adc_buf, ADC_BUF_SIZE);
}

void adc_process_loop(void)
{
    for (;;) {
        if (adc_frame_ready) {
            uint8_t frame = adc_frame_ready;
            adc_frame_ready = 0;

            /* Process adc_frame[] here.
               The DMA is writing the other half. */
            (void)frame;

            /* SCB cache maintenance on Cortex-M7 (see below) */
        }
        __WFI();
    }
}
/* ---- End of the article's code ---- */

/* BOARD: what CubeMX would generate for the article's hadc1 (ADC1 continuous, DMA2 Stream 0
 * channel 0, circular, half-word). */
void HAL_ADC_MspInit(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance != ADC1) return;
    __HAL_RCC_ADC1_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE();

    hdma_adc1.Instance = DMA2_Stream0;                  /* ADC1 = DMA2 stream 0 channel 0 (RM0368 DMA2 request map) */
    hdma_adc1.Init.Channel = DMA_CHANNEL_0;
    hdma_adc1.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_adc1.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_adc1.Init.MemInc = DMA_MINC_ENABLE;
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    hdma_adc1.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
    hdma_adc1.Init.Mode = DMA_CIRCULAR;                 /* circular: the pointer wraps by itself */
    hdma_adc1.Init.Priority = DMA_PRIORITY_LOW;
    hdma_adc1.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
    HAL_DMA_Init(&hdma_adc1);
    __HAL_LINKDMA(hadc, DMA_Handle, hdma_adc1);

    HAL_NVIC_SetPriority(DMA2_Stream0_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn);
}

void DMA2_Stream0_IRQHandler(void) { HAL_DMA_IRQHandler(&hdma_adc1); }
void SysTick_Handler(void)         { HAL_IncTick(); }

int main(void)
{
    blackpill_clock_84mhz();
    HAL_Init();                         /* SysTick 1 ms from the 84 MHz clock, priority grouping 4 */
    led_init();

    hadc1.Instance = ADC1;
    hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;      /* 84 / 4 = 21 MHz (max 36) */
    hadc1.Init.Resolution = ADC_RESOLUTION_12B;
    hadc1.Init.ScanConvMode = DISABLE;
    hadc1.Init.ContinuousConvMode = ENABLE;                    /* convert forever ... */
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion = 1;
    hadc1.Init.DMAContinuousRequests = ENABLE;                 /* ... and keep issuing DMA requests (DDS) */
    hadc1.Init.EOCSelection = ADC_EOC_SEQ_CONV;
    if (HAL_ADC_Init(&hadc1) != HAL_OK) fail_mask |= 1u << 4;

    adc_dma_init();

    while (ht_count + tc_count < 400) { __WFI(); }
    HAL_ADC_Stop_DMA(&hadc1);
    if (ht_count < 190 || tc_count < 190) fail_mask |= 1u << 5;

    self_test_ok = (fail_mask == 0);
    if (self_test_ok) { led_on(); adc_process_loop(); }
    for (;;) led_blink(1, 80);
}
