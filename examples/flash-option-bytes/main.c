/*
 * Flash option bytes, RDP, BOR, WRP and OTP: READ-ONLY inspection on an STM32F401 (Black Pill).
 * Article: https://blog.carrese.eu/articles/2026-06-21-stm32-flash-option-bytes-rdp-otp/
 *
 * By default this program only READS FLASH->OPTCR (RDP level, BOR level, user bits, write-protect
 * bits) and the OTP area (0x1FFF7800, 16 blocks of 32 bytes + 16 lock bytes), decodes them and
 * shows them in the variables below and on USART1 (PA9, 115200 8N1, 16 MHz HSI). The LED blinks
 * (RDP level + 1) times, pause, repeat: 1 blink = level 0 (a fresh board).
 *
 * The article's programming code (RDP level 1 on F4) is compiled only when
 * I_UNDERSTAND_THIS_IS_IRREVERSIBLE is defined, which no build in this repository does. RDP
 * level 1 blocks debugger access to flash and going back to level 0 mass-erases the chip; level 2,
 * OTP writes, write protection and BOR changes are not implemented at all.
 *
 * Variables to watch with a debugger: ob (decoded option bytes), otp_used_blocks.
 */
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

#ifdef I_UNDERSTAND_THIS_IS_IRREVERSIBLE
/* ---- Code from the article ---- */
static void option_bytes_set_rdp_level1(void)
{
    /* Option byte programming sequence on STM32F4 */
    FLASH->OPTKEYR = 0x08192A3B;         /* unlock OPTKEY1 */
    FLASH->OPTKEYR = 0x4C5D6E7F;         /* unlock OPTKEY2 */

    /* Wait for option byte unlock */
    while (FLASH->SR & FLASH_SR_BSY);     /* FIX: wait until no operation is running (was: while (!(... & BSY))) */
    FLASH->OPTCR = (FLASH->OPTCR & ~FLASH_OPTCR_RDP_Msk)  /* clear RDP field */
                  | (0xBB << FLASH_OPTCR_RDP_Pos);          /* Level 1 */

    /* Launch option byte loading */
    FLASH->OPTCR |= FLASH_OPTCR_OPTSTRT;  /* start option byte programming */
    while (FLASH->SR & FLASH_SR_BSY);     /* wait for completion */

    /* Required: system reset to apply the new option byte */
    NVIC_SystemReset();
}
/* ---- End of the article's code ---- */
#endif

typedef struct {
    uint32_t optcr;       /* raw FLASH->OPTCR */
    uint32_t rdp_byte;    /* 0xAA = level 0, 0xCC = level 2, anything else = level 1 */
    uint32_t rdp_level;
    uint32_t bor_lev;     /* F4 encoding: 0 = level 3 (2.7 V), 1 = level 2, 2 = level 1, 3 = off */
    uint32_t wdg_sw;      /* 1 = software watchdog, 0 = IWDG started by hardware */
    uint32_t nrst_stop, nrst_stdby;
    uint32_t wrp_sectors; /* bit n = 1 when sector n is write-protected (nWRP is active low) */
} ob_info_t;

volatile ob_info_t ob;
volatile uint32_t otp_used_blocks;

static void usart1_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    (void)RCC->APB2ENR;
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER9) | GPIO_MODER_MODER9_1;   /* PA9 = AF7 */
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFu << 4)) | (7u << 4);
    USART1->BRR = 139;                    /* 16 MHz / 115200 */
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE;
}

static void out(const char *fmt, ...)         /* printf-like, to USART1 */
{
    char buf[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    for (const char *p = buf; *p; p++) {
        while (!(USART1->SR & USART_SR_TXE)) { }
        USART1->DR = (uint8_t)*p;
    }
}

static void decode_option_bytes(void)
{
    uint32_t o = FLASH->OPTCR;            /* reading is harmless */
    ob.optcr       = o;
    ob.rdp_byte    = (o & FLASH_OPTCR_RDP_Msk) >> FLASH_OPTCR_RDP_Pos;
    ob.rdp_level   = ob.rdp_byte == 0xAA ? 0u : ob.rdp_byte == 0xCC ? 2u : 1u;
    ob.bor_lev     = (o & FLASH_OPTCR_BOR_LEV_Msk) >> FLASH_OPTCR_BOR_LEV_Pos;
    ob.wdg_sw      = (o & FLASH_OPTCR_WDG_SW) ? 1u : 0u;
    ob.nrst_stop   = (o & FLASH_OPTCR_nRST_STOP) ? 1u : 0u;
    ob.nrst_stdby  = (o & FLASH_OPTCR_nRST_STDBY) ? 1u : 0u;
    ob.wrp_sectors = (~(o & FLASH_OPTCR_nWRP_Msk) & FLASH_OPTCR_nWRP_Msk) >> FLASH_OPTCR_nWRP_Pos;
}

static void report(void)
{
    static const char *const bor[4] = { "level 3 (2.7-3.6 V)", "level 2 (2.4-2.7 V)", "level 1 (2.1-2.4 V)", "off" };
    out("\r\nFLASH_OPTCR = 0x%08lX\r\n", (unsigned long)ob.optcr);
    out("RDP         = 0x%02lX -> level %lu\r\n", (unsigned long)ob.rdp_byte, (unsigned long)ob.rdp_level);
    out("BOR_LEV     = %lu -> BOR %s\r\n", (unsigned long)ob.bor_lev, bor[ob.bor_lev & 3u]);
    out("WDG_SW      = %lu (%s)\r\n", (unsigned long)ob.wdg_sw, ob.wdg_sw ? "software IWDG" : "hardware IWDG");
    out("nRST_STOP   = %lu, nRST_STDBY = %lu\r\n", (unsigned long)ob.nrst_stop, (unsigned long)ob.nrst_stdby);
    out("WRP sectors = 0x%03lX (bit n = sector n protected)\r\n", (unsigned long)ob.wrp_sectors);

    /* OTP: 16 blocks of 32 bytes at 0x1FFF7800, lock bytes at 0x1FFF7A00 (RM0368, OTP area). */
    const uint32_t *otp = (const uint32_t *)FLASH_OTP_BASE;
    const uint8_t  *lock = (const uint8_t *)(FLASH_OTP_BASE + 16 * 32);
    otp_used_blocks = 0;
    for (uint32_t b = 0; b < 16; b++) {
        int blank = 1;
        for (uint32_t w = 0; w < 8; w++) if (otp[b * 8 + w] != 0xFFFFFFFFu) blank = 0;
        if (!blank) otp_used_blocks++;
        out("OTP block %2lu: %s, lock byte 0x%02X (%s)\r\n", (unsigned long)b, blank ? "blank" : "programmed",
               lock[b], lock[b] == 0xFF ? "unlocked" : "LOCKED");
    }
    out("Device ID %08lX, flash %u KB\r\n", (unsigned long)DBGMCU->IDCODE, *(const uint16_t *)FLASHSIZE_BASE);
}

int main(void)
{
    led_init();
    usart1_init();
    decode_option_bytes();
    report();

#ifdef I_UNDERSTAND_THIS_IS_IRREVERSIBLE
    /* Sets RDP level 1: the debugger loses access to flash until a mass erase. */
    if (ob.rdp_level == 0) option_bytes_set_rdp_level1();
#endif

    for (;;) {
        led_blink(ob.rdp_level + 1u, 150);
        delay_ms(1500);
    }
}
