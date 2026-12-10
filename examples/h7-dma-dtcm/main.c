/*
 * STM32H7: DMA1/DMA2 cannot reach DTCM - buffers stay empty with the default linker script.
 * Article: https://blog.carrese.eu/articles/2026-12-02-stm32h7-dma-dtcm-buffers-linker-script/
 *
 * The linker script (h743-dma.ld) puts .data/.bss in DTCM, like CubeIDE does, plus the
 * .dma_buffer section in D2 SRAM from the article. The demo runs two memory-to-memory transfers
 * on DMA1 Stream 0:
 *   1. from a buffer in .bss (DTCM) -> transfer error (TEIF), the destination stays empty;
 *   2. from a DMA_BUFFER (D2 SRAM)  -> transfer complete, the data arrives.
 * dma12_can_reach() from the article predicts both results.
 *
 * Board: Nucleo-H743ZI (64 MHz HSI after reset, no clock setup, caches off).
 * LEDs: LD1 green PB0 = both results as expected; LD3 red PB14 = something unexpected.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "stm32h7xx.h"

/* ---- Code from the article ---- */
/* STM32H743: AXI SRAM (D1) and SRAM1..3 (D2), per RM0433 memory map.
   DTCM (0x20000000) and ITCM (0x00000000) are deliberately excluded. */
static bool dma12_can_reach(const void *p, size_t len)
{
    uintptr_t a = (uintptr_t)p;
    uintptr_t e = a + len;               /* one past the end */
    if (len == 0U) return false;
    if (a >= 0x24000000UL && e <= 0x24080000UL) return true; /* AXI SRAM 512 KB */
    if (a >= 0x30000000UL && e <= 0x30048000UL) return true; /* SRAM1+2+3 288 KB */
    return false;
}

#define DMA_BUF_CHECK(p, n)  do { if (!dma12_can_reach((p), (n))) { __BKPT(0); } } while (0)

#define DMA_BUFFER  __attribute__((section(".dma_buffer"), aligned(32)))

/* ---- Buffers ---- */
#define LEN 64u
static uint8_t dtcm_src[LEN];                 /* .bss -> DTCM with this linker script */
DMA_BUFFER static uint8_t d2_src[LEN];
DMA_BUFFER static uint8_t d2_dst[LEN];

enum dma_result { DMA_OK, DMA_ERROR, DMA_TIMEOUT };

/* Memory-to-memory copy on DMA1 Stream 0 (polling). M2M needs the FIFO (direct mode off). */
static enum dma_result dma1_copy(const void *src, void *dst, uint32_t len)
{
    DMA_Stream_TypeDef *s = DMA1_Stream0;
    s->CR &= ~DMA_SxCR_EN;
    while (s->CR & DMA_SxCR_EN) { }
    DMA1->LIFCR = DMA_LIFCR_CTCIF0 | DMA_LIFCR_CHTIF0 | DMA_LIFCR_CTEIF0
                | DMA_LIFCR_CDMEIF0 | DMA_LIFCR_CFEIF0;
    s->PAR  = (uint32_t)src;                   /* M2M: source in PAR */
    s->M0AR = (uint32_t)dst;
    s->NDTR = len;
    s->FCR  = DMA_SxFCR_DMDIS | DMA_SxFCR_FTH; /* FIFO on, full threshold */
    s->CR   = DMA_SxCR_DIR_1                   /* memory-to-memory */
            | DMA_SxCR_PINC | DMA_SxCR_MINC;   /* byte sizes */
    s->CR  |= DMA_SxCR_EN;

    for (uint32_t t = 0; t < 1000000u; t++) {
        uint32_t isr = DMA1->LISR;
        if (isr & DMA_LISR_TEIF0) return DMA_ERROR;
        if (isr & DMA_LISR_TCIF0) return DMA_OK;
    }
    return DMA_TIMEOUT;
}

static void leds_init(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOBEN;
    (void)RCC->AHB4ENR;
    GPIOB->MODER = (GPIOB->MODER & ~(GPIO_MODER_MODE0 | GPIO_MODER_MODE14))
                 | GPIO_MODER_MODE0_0 | GPIO_MODER_MODE14_0;
}

volatile enum dma_result result_dtcm, result_d2;   /* inspect with a debugger */

int main(void)
{
    leds_init();
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
    RCC->AHB2ENR |= RCC_AHB2ENR_D2SRAM1EN | RCC_AHB2ENR_D2SRAM2EN | RCC_AHB2ENR_D2SRAM3EN;
    (void)RCC->AHB2ENR;

    for (uint32_t i = 0; i < LEN; i++) {
        dtcm_src[i] = (uint8_t)(i + 1u);
        d2_src[i] = (uint8_t)(i + 1u);
    }

    /* 1. Source in DTCM: the check says no, the DMA agrees */
    memset(d2_dst, 0, LEN);
    bool reach_dtcm = dma12_can_reach(dtcm_src, LEN);
    result_dtcm = dma1_copy(dtcm_src, d2_dst, LEN);
    bool dst_empty = (d2_dst[0] == 0u) && (d2_dst[LEN - 1u] == 0u);

    /* 2. Source in D2 SRAM: the check passes, the copy works */
    memset(d2_dst, 0, LEN);
    DMA_BUF_CHECK(d2_src, LEN);
    DMA_BUF_CHECK(d2_dst, LEN);
    result_d2 = dma1_copy(d2_src, d2_dst, LEN);

    bool ok = !reach_dtcm && result_dtcm == DMA_ERROR && dst_empty
           && result_d2 == DMA_OK && memcmp(d2_src, d2_dst, LEN) == 0;

    GPIOB->BSRR = ok ? GPIO_BSRR_BS0 : GPIO_BSRR_BS14;
    for (;;) { __WFI(); }
}
