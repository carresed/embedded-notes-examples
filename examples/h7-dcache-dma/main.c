/*
 * STM32H743: D-Cache and DMA coherency, shown with memory-to-memory DMA1 transfers.
 * Article: https://blog.carrese.eu/articles/2026-06-14-stm32h7-dcache-dma-coherency/
 *
 * Board: Nucleo-H743ZI (64 MHz HSI after reset, no clock setup).
 * I- and D-cache are enabled. Buffers in AXI SRAM are cacheable (write-back, write-allocate);
 * a 16 KB MPU region at 0x24004000 is non-cacheable. DMA1 Stream 0 copies src -> dst:
 *   1. TX path: the CPU fills a cacheable buffer; copy WITHOUT clean (stale data arrives),
 *      then WITH SCB_CleanDCache_by_Addr (correct data arrives);
 *   2. RX path: the CPU reads a cacheable destination before the DMA writes it; read WITHOUT
 *      invalidate (stale), then WITH SCB_InvalidateDCache_by_Addr (fresh);
 *   3. buffers in the non-cacheable region need no maintenance.
 * The "without maintenance" cases are the bug the article describes; they are only recorded
 * (stale_tx, stale_rx). They depend on cache behaviour, not on a race: 256 bytes stay in the cache.
 * LEDs: LD1 green (PB0) = every case with correct handling worked; LD3 red (PB14) = a failure.
 */
#include <stdint.h>
#include <string.h>
#include "stm32h7xx.h"
#include "cmsis_compiler.h"

#define DMA_BUF_SIZE  256

/* ---- Code from the article ---- */
/* 32-byte aligned DMA buffers (the article's SPI example uses dma_tx / dma_rx) */
static __ALIGNED(32) uint8_t dma_tx[DMA_BUF_SIZE];
static __ALIGNED(32) uint8_t dma_rx[DMA_BUF_SIZE];

/* Non-cacheable pool: in the linker script (section .noncacheable) at 0x24004000 */
__attribute__((section(".noncacheable"), aligned(32)))
static uint8_t dma_pool[4096];
/* ---- End of the article's code ---- */
static __attribute__((section(".noncacheable"), aligned(32))) uint8_t nc_dst[DMA_BUF_SIZE];

/* BOARD: the article's MPU_Config_DMA_Pool() uses the HAL (HAL_MPU_ConfigRegion); this is the
 * same region (0x24004000, 16 KB, TEX = 001, C = 0, B = 0, S = 0, full access, no execute)
 * written to the MPU registers. FIX: the article had IsBufferable = BUFFERABLE (B = 1), which
 * with TEX = 001 and C = 0 is a reserved encoding on Cortex-M7. */
static void MPU_Config_DMA_Pool(void)
{
    __DMB();
    MPU->CTRL = 0;                                         /* disable MPU */
    MPU->RNR  = 1;                                         /* region number */
    MPU->RBAR = 0x24004000UL;                              /* base, aligned to the size */
    MPU->RASR = MPU_RASR_XN_Msk                            /* DisableExec */
              | (3UL << MPU_RASR_AP_Pos)                   /* AP = 011 full access */
              | (1UL << MPU_RASR_TEX_Pos)                  /* TEX = 001, C = B = S = 0: normal, non-cacheable */
              | (13UL << MPU_RASR_SIZE_Pos)                /* SIZE = log2(16 KB) - 1 = 13 */
              | MPU_RASR_ENABLE_Msk;
    MPU->CTRL = MPU_CTRL_PRIVDEFENA_Msk | MPU_CTRL_ENABLE_Msk;   /* PRIVDEFENA: default map elsewhere */
    __DSB();
    __ISB();
}

enum { DMA_OK, DMA_ERROR, DMA_TIMEOUT };

/* Memory-to-memory copy on DMA1 Stream 0 (polling); M2M needs the FIFO (direct mode off). */
static int dma1_copy(const void *src, void *dst, uint32_t len)
{
    DMA_Stream_TypeDef *s = DMA1_Stream0;
    s->CR &= ~DMA_SxCR_EN;
    while (s->CR & DMA_SxCR_EN) { }
    DMA1->LIFCR = DMA_LIFCR_CTCIF0 | DMA_LIFCR_CHTIF0 | DMA_LIFCR_CTEIF0
                | DMA_LIFCR_CDMEIF0 | DMA_LIFCR_CFEIF0;
    s->PAR  = (uint32_t)src;
    s->M0AR = (uint32_t)dst;
    s->NDTR = len;
    s->FCR  = DMA_SxFCR_DMDIS | DMA_SxFCR_FTH;
    s->CR   = DMA_SxCR_DIR_1 | DMA_SxCR_PINC | DMA_SxCR_MINC;   /* memory-to-memory, bytes */
    s->CR  |= DMA_SxCR_EN;
    for (uint32_t t = 0; t < 1000000u; t++) {
        uint32_t isr = DMA1->LISR;
        if (isr & DMA_LISR_TEIF0) return DMA_ERROR;
        if (isr & DMA_LISR_TCIF0) return DMA_OK;
    }
    return DMA_TIMEOUT;
}

/* Reads through the cache (volatile: the compiler must really load). */
static int same(const volatile uint8_t *a, const volatile uint8_t *b, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return 1;
}

static void fill(volatile uint8_t *p, uint32_t n, uint8_t seed)
{
    for (uint32_t i = 0; i < n; i++) p[i] = (uint8_t)(seed + i);
}

volatile int stale_tx, stale_rx;     /* 1 = the missing maintenance showed up (expected) */
volatile int checks_failed;

static void expect(int cond) { if (!cond) checks_failed++; }

int main(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOBEN;
    (void)RCC->AHB4ENR;
    GPIOB->MODER = (GPIOB->MODER & ~(GPIO_MODER_MODE0 | GPIO_MODER_MODE14))
                 | GPIO_MODER_MODE0_0 | GPIO_MODER_MODE14_0;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
    (void)RCC->AHB1ENR;

    memset(nc_dst, 0, sizeof nc_dst);        /* NOLOAD section: uninitialised */
    memset(dma_pool, 0, sizeof dma_pool);
    MPU_Config_DMA_Pool();                   /* MPU first, then the caches */
    SCB_EnableICache();
    SCB_EnableDCache();
    expect((SCB->CCR & SCB_CCR_DC_Msk) != 0);

    /* 1. TX path: CPU writes dma_tx (cached, dirty), DMA reads SRAM -> nc_dst (CPU reads it uncached) */
    fill(dma_tx, DMA_BUF_SIZE, 1);
    expect(dma1_copy(dma_tx, nc_dst, DMA_BUF_SIZE) == DMA_OK);
    stale_tx = !same(dma_tx, nc_dst, DMA_BUF_SIZE);          /* no clean: DMA saw the old SRAM (zeros) */

    SCB_CleanDCache_by_Addr((uint32_t *)dma_tx, DMA_BUF_SIZE);   /* article: clean before the DMA reads */
    expect(dma1_copy(dma_tx, nc_dst, DMA_BUF_SIZE) == DMA_OK);
    expect(same(dma_tx, nc_dst, DMA_BUF_SIZE));

    /* 2. RX path: DMA writes dma_rx (cacheable) from nc_dst (uncached, filled by the CPU) */
    fill(nc_dst, DMA_BUF_SIZE, 100);
    memset(dma_rx, 0, DMA_BUF_SIZE);
    SCB_CleanInvalidateDCache_by_Addr((uint32_t *)dma_rx, DMA_BUF_SIZE);  /* no dirty line may be evicted over the DMA data */
    /* the CPU reads it first: the lines are now cached (old data) */
    for (uint32_t i = 0; i < DMA_BUF_SIZE; i++) (void)*(volatile uint8_t *)&dma_rx[i];
    expect(dma1_copy(nc_dst, dma_rx, DMA_BUF_SIZE) == DMA_OK);
    stale_rx = !same(dma_rx, nc_dst, DMA_BUF_SIZE);          /* no invalidate: CPU reads the stale lines */

    SCB_InvalidateDCache_by_Addr((uint32_t *)dma_rx, DMA_BUF_SIZE);  /* article: invalidate after the DMA */
    expect(same(dma_rx, nc_dst, DMA_BUF_SIZE));

    /* 3. Non-cacheable region: no maintenance at all, in both directions */
    fill(dma_pool, 1024, 7);
    expect(dma1_copy(dma_pool, dma_pool + 2048, 1024) == DMA_OK);
    expect(same(dma_pool, dma_pool + 2048, 1024));
    fill(dma_pool + 1024, 1024, 50);
    expect(dma1_copy(dma_pool + 1024, dma_pool + 3072, 1024) == DMA_OK);
    expect(same(dma_pool + 1024, dma_pool + 3072, 1024));

    GPIOB->BSRR = (checks_failed == 0) ? GPIO_BSRR_BS0 : GPIO_BSRR_BS14;
    for (;;) { __WFI(); }
}
