/*
 * Dual-bank flash on the STM32G474: program Bank 2, check it, swap the banks (STM32G474).
 * Article: https://blog.carrese.eu/articles/2026-06-13-stm32-dual-bank-flash-swap-ota/
 *
 * Board: NUCLEO-G474RE, 16 MHz HSI, LD2 on PA5.
 *
 * The program is linked into Bank 1 only (g474-bank1.ld). It never changes an option byte:
 *   1. decodes FLASH_OPTR (DBANK, BFB2) and SYSCFG_MEMRMP.FB_MODE into `info`;
 *   2. ota_program_bank2() (the article's function, corrected) erases Bank 2 and programs a small
 *      test image into it, with a header and a CRC-32; Bank 2 must not hold anything you need;
 *   3. swaps the banks at run time with SYSCFG_MEMRMP.FB_MODE from a function running in SRAM,
 *      reads the first words at 0x08000000 / 0x08040000 in the swapped state, and swaps back.
 *      FB_MODE is volatile: a reset restores the normal mapping.
 * The persistent swap (BFB2 option byte + OBL_LAUNCH, bank_swap() in the article) and the
 * failsafe rollback that calls it are compiled only with I_UNDERSTAND_THIS_IS_IRREVERSIBLE (see the
 * README): it changes option bytes and the board then boots from Bank 2, i.e. from the test image.
 *
 * Result: LD2 blinks fast = swap test passed, solid on = failed, slow blink = the device is in
 * single-bank mode (DBANK = 0), nothing was touched. Debugger: `info`, `result`.
 */
#include <stdint.h>
#include "stm32g4xx.h"

#define LED_PIN          5U
#define BANK1_START      0x08000000UL
#define MAX_BOOT_ATTEMPTS 3u

typedef struct {
    uint32_t optr, dbank, bfb2, fb_mode, flash_kb;
    uint32_t bank1_word0, bank2_word0;           /* normal mapping */
    uint32_t swapped_bank1_word0, swapped_bank2_word0;
    int32_t  ota_rc;                             /* ota_program_bank2() return code */
} info_t;
volatile info_t info;
volatile uint32_t result;                        /* 1 = pass, 2 = fail, 3 = single bank */
volatile uint32_t rollback_requested;            /* EXAMPLE: set instead of swapping in the default build */

/* EXAMPLE: the article's compute_crc32() is not given; plain CRC-32 (IEEE, reflected) */
static uint32_t compute_crc32(const void *p, uint32_t n)
{
    const uint8_t *b = p;
    uint32_t crc = 0xFFFFFFFFu;
    while (n--) {
        crc ^= *b++;
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

/* ---- Code from the article ---- */
#define BANK2_START  0x08040000UL
#define BANK2_END    0x0807FFFFUL

typedef struct {
    uint32_t magic;        /* validation constant */
    uint32_t crc32;        /* firmware CRC */
    uint32_t size;         /* firmware size in bytes */
    uint32_t version;      /* monotonic version number */
} firmware_header_t;

#ifdef I_UNDERSTAND_THIS_IS_IRREVERSIBLE
/* FIX: the G4 has no FLASH_OPTCR / BKSEL / FB_MODE option bit. The persistent boot-bank choice is
 * the BFB2 option byte (needs DBANK = 1), loaded with OBL_LAUNCH, which resets the MCU. */
void bank_swap(void)
{
    FLASH->KEYR  = 0x45670123;
    FLASH->KEYR  = 0xCDEF89AB;
    FLASH->OPTKEYR = 0x08192A3B;
    FLASH->OPTKEYR = 0x4C5D6E7F;
    while (FLASH->SR & FLASH_SR_BSY);

    FLASH->OPTR ^= FLASH_OPTR_BFB2;          /* toggle the boot bank (needs DBANK = 1) */
    FLASH->CR |= FLASH_CR_OPTSTRT;
    while (FLASH->SR & FLASH_SR_BSY);

    FLASH->CR |= FLASH_CR_OBL_LAUNCH;       /* reload the option bytes: resets the MCU */
}
#else
void bank_swap(void) { rollback_requested = 1; }   /* EXAMPLE: harmless stand-in, no option byte is touched */
#endif

int ota_program_bank2(const uint8_t *data, uint32_t len,
                      const firmware_header_t *hdr)
{
    uint32_t addr = BANK2_START;

    /* EXAMPLE: clear stale flags (errors are cleared by writing 1) */
    FLASH->SR = FLASH_SR_EOP | FLASH_SR_OPERR | FLASH_SR_PROGERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR |
                FLASH_SR_SIZERR | FLASH_SR_PGSERR | FLASH_SR_MISERR | FLASH_SR_FASTERR;

    /* 1. Unlock flash */
    FLASH->KEYR = 0x45670123;
    FLASH->KEYR = 0xCDEF89AB;

    /* 2. Erase all pages in Bank 2 */
    for (uint32_t page = 0; page < 128; page++) {                /* FIX: 128 pages of 2 KB = 256 KB (was 64) */
        /* FIX: FLASH_CR_BKER selects Bank 2; without it pages 0-63 of Bank 1 (the running code) are erased */
        FLASH->CR = (page << FLASH_CR_PNB_Pos) | FLASH_CR_BKER | FLASH_CR_PER | FLASH_CR_STRT;
        while (FLASH->SR & FLASH_SR_BSY);
        if (FLASH->SR & FLASH_SR_PGSERR) return -1;
    }
    FLASH->CR = 0;

    /* 3. Program each word */
    FLASH->CR = FLASH_CR_PG;                /* enable programming */
    for (uint32_t i = 0; i < len; i += 4) {
        *(volatile uint32_t *)(addr + i) = *(const uint32_t *)(data + i);
        while (FLASH->SR & FLASH_SR_BSY);
        if (FLASH->SR & FLASH_SR_PROGERR) { FLASH->CR &= ~FLASH_CR_PG; return -2; }   /* FIX: PGPERR does not exist on the G4 */
    }
    FLASH->CR &= ~FLASH_CR_PG;

    /* 4. Validate CRC */
    uint32_t computed_crc = compute_crc32((void *)BANK2_START, hdr->size);
    if (computed_crc != hdr->crc32) return -3;

    /* 5. Request bank swap */
    bank_swap();   /* FIX: BFB2 + OBL_LAUNCH (was FLASH_OPTCR/BKSEL, which the G4 does not have) */
    return 0;      /* with OBL_LAUNCH the MCU has been reset before this point */
}
/* ---- End of the article's code ---- */

/* ---- Failsafe fallback, from the article ---- */
static void failsafe_check(void)
{
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN | RCC_APB1ENR1_RTCAPBEN;
    (void)RCC->APB1ENR1;
    PWR->CR1 |= PWR_CR1_DBP;                    /* EXAMPLE: backup registers are write protected */

    /* Bootloader: check boot attempt counter */
    uint32_t attempts = TAMP->BKP0R;            /* FIX: the G4 backup registers are in TAMP (RTC->BKP0R is L4) */
    if (attempts > MAX_BOOT_ATTEMPTS) {
        /* Rollback: swap back to the other bank */
        bank_swap();
        TAMP->BKP0R = 0;                        /* reset counter */
        NVIC_SystemReset();
    }
    TAMP->BKP0R = attempts + 1;                 /* increment */

    /* Jump to application... */

    /* Application startup must clear the counter */
    TAMP->BKP0R = 0;                            /* EXAMPLE: "the application started fine" */
}
/* ---- End of the failsafe code ---- */

/* Runs from SRAM (.ramfunc is copied to RAM by main()): swaps the banks with SYSCFG_MEMRMP.FB_MODE,
 * reads the first word seen at 0x08000000 and 0x08040000, and swaps back. Code in flash must not
 * run while the mapping is swapped, and nothing it calls may live in flash (no calls, no libc). */
__attribute__((section(".ramfunc"), noinline, long_call))
static void swap_probe_ram(volatile uint32_t out[2])
{
    __disable_irq();
    FLASH->ACR &= ~(FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_PRFTEN);
    FLASH->ACR |= FLASH_ACR_ICRST | FLASH_ACR_DCRST;          /* flush the ART caches */
    FLASH->ACR &= ~(FLASH_ACR_ICRST | FLASH_ACR_DCRST);

    SYSCFG->MEMRMP |= SYSCFG_MEMRMP_FB_MODE;                  /* Bank 2 now appears at 0x08000000 */
    __DSB();
    out[0] = *(volatile uint32_t *)BANK1_START;
    out[1] = *(volatile uint32_t *)BANK2_START;
    SYSCFG->MEMRMP &= ~SYSCFG_MEMRMP_FB_MODE;                 /* back to the normal mapping */
    __DSB();

    FLASH->ACR |= FLASH_ACR_ICRST | FLASH_ACR_DCRST;
    FLASH->ACR &= ~(FLASH_ACR_ICRST | FLASH_ACR_DCRST);
    FLASH->ACR |= FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_PRFTEN;
    __enable_irq();
}

/* EXAMPLE: the test image: 4 words of "vector table" (SP, reset vector, ...) plus padding;
 * 8-byte multiple because the G4 programs double words. */
static const uint32_t test_image[16] __attribute__((aligned(8))) = {
    0x20017FF0u, 0x08000101u, 0x08000103u, 0x08000105u, 0xB0A4B0A4u, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
};

static void led_set(int on) { GPIOA->BSRR = 1U << (LED_PIN + (on ? 0 : 16)); }
static void led_delay(uint32_t n) { for (volatile uint32_t i = 0; i < n; i++) { } }

int main(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;
    GPIOA->MODER = (GPIOA->MODER & ~(3U << (2 * LED_PIN))) | (1U << (2 * LED_PIN));

    extern uint32_t __ramfunc_start, __ramfunc_end, __ramfunc_load;
    for (uint32_t *s = &__ramfunc_load, *d = &__ramfunc_start; d < &__ramfunc_end; ) *d++ = *s++;
    __DSB(); __ISB();

    failsafe_check();

    info.optr     = FLASH->OPTR;
    info.dbank    = (FLASH->OPTR & FLASH_OPTR_DBANK) ? 1u : 0u;
    info.bfb2     = (FLASH->OPTR & FLASH_OPTR_BFB2) ? 1u : 0u;
    info.fb_mode  = (SYSCFG->MEMRMP & SYSCFG_MEMRMP_FB_MODE) ? 1u : 0u;
    info.flash_kb = *(const uint16_t *)FLASHSIZE_BASE;

    if (!info.dbank || info.flash_kb != 512u) {          /* single bank: Bank 2 is not at 0x08040000 */
        result = 3;
        for (;;) { led_set(1); led_delay(800000); led_set(0); led_delay(800000); }
    }

    firmware_header_t hdr = { 0x464D5748u, 0, sizeof test_image, 1 };
    hdr.crc32 = compute_crc32(test_image, sizeof test_image);
    info.ota_rc = ota_program_bank2((const uint8_t *)test_image, sizeof test_image, &hdr);

    uint32_t seen[2] = { 0, 0 };
    info.bank1_word0 = *(volatile uint32_t *)BANK1_START;
    info.bank2_word0 = *(volatile uint32_t *)BANK2_START;
    swap_probe_ram(seen);
    info.swapped_bank1_word0 = seen[0];
    info.swapped_bank2_word0 = seen[1];

    /* Swapped: 0x08000000 shows what Bank 2 holds (the test image), 0x08040000 shows Bank 1 */
    result = (info.ota_rc == 0 &&
              info.swapped_bank1_word0 == test_image[0] &&
              info.swapped_bank2_word0 == info.bank1_word0 &&
              info.bank2_word0 == test_image[0]) ? 1u : 2u;

    for (;;) {
        if (result == 1) { led_set(1); led_delay(120000); led_set(0); led_delay(120000); }
        else led_set(1);
    }
}
