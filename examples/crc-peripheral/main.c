/*
 * Hardware CRC unit vs software CRC-32 (STM32F401).
 * Article: https://blog.carrese.eu/articles/2026-07-06-stm32-crc-peripheral-hardware-checksum/
 *
 * The F401 CRC unit (RM0368, chapter "CRC calculation unit") is fixed: polynomial 0x04C11DB7, initial
 * value 0xFFFFFFFF, 32-bit writes, no bit reflection, no output XOR (CRC-32/MPEG-2). The standard
 * CRC-32 (zlib, Ethernet, PKZIP) needs reflected input and output plus a final XOR; on the F4 that is
 * done with __RBIT() on every input word and on the result. The program checks:
 *   1. one-shot hardware CRC == software CRC-32/MPEG-2
 *   2. the article's "XOR only" is NOT the standard CRC-32 (shown on purpose)
 *   3. RBIT + XOR hardware CRC == software standard CRC-32, and the usual check value 0xCBF43926
 *   4. streaming over two blocks (no reset between) == one-shot over both
 * Result: LED PC13 (active low) fast blink = all checks passed, solid on = a check failed; the global
 * variable `failed_mask` (bit n = check n failed) is readable with a debugger.
 * Board: WeAct Black Pill STM32F401, 16 MHz HSI. No extra hardware.
 */
#include <stdint.h>
#include <string.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

volatile uint32_t failed_mask;
volatile uint32_t hw_std, sw_std, hw_mpeg2, sw_mpeg2, hw_xor_only;   /* for the debugger */

/* ---- Software references ---- */
/* CRC-32/MPEG-2: poly 0x04C11DB7, init 0xFFFFFFFF, MSB first, no output XOR. Bytes are fed in memory
 * order but each little-endian 32-bit word is fed as a whole, like the hardware (MSB of the word first). */
static uint32_t sw_crc32_mpeg2_words(const uint32_t *w, unsigned n)
{
    uint32_t crc = 0xFFFFFFFFu;
    while (n--) {
        crc ^= *w++;
        for (int i = 0; i < 32; i++)
            crc = (crc & 0x80000000u) ? (crc << 1) ^ 0x04C11DB7u : (crc << 1);
    }
    return crc;
}

/* Standard CRC-32 (CRC-32/ISO-HDLC): reflected, poly 0xEDB88320, init and final XOR 0xFFFFFFFF, byte stream. */
static uint32_t sw_crc32_std(const uint8_t *p, unsigned n)
{
    uint32_t crc = 0xFFFFFFFFu;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++)
            crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);
    }
    return ~crc;
}

/* ---- Code from the article (with the article's buffers replaced by test data) ---- */
static uint32_t hw_crc_words(const uint32_t *src, unsigned words)   /* one-shot, F4 raw result */
{
    CRC->CR = CRC_CR_RESET;
    for (unsigned i = 0; i < words; i++) {
        CRC->DR = src[i];
    }
    return CRC->DR;
}

static uint32_t hw_crc32_std_words(const uint32_t *src, unsigned words)
{
    CRC->CR = CRC_CR_RESET;
    for (unsigned i = 0; i < words; i++) {
        /* FIX: the article XORed the MPEG-2 result with 0xFFFFFFFF, which is not the standard CRC-32;
         * the bits of every input word and of the result must be reversed too. */
        CRC->DR = __RBIT(src[i]);
    }
    return __RBIT(CRC->DR) ^ 0xFFFFFFFFu;
}
/* ---- End of the article's code ---- */

static uint32_t buf[256];

static const char check_str[12] = { '1','2','3','4','5','6','7','8','9','A','B','C' };

int main(void)
{
    led_init();
    RCC->AHB1ENR |= RCC_AHB1ENR_CRCEN;
    (void)RCC->AHB1ENR;

    uint32_t x = 12345u;
    for (int i = 0; i < 256; i++) { x = x * 1664525u + 1013904223u; buf[i] = x; }

    /* 1. one-shot, raw (CRC-32/MPEG-2) */
    hw_mpeg2 = hw_crc_words(buf, 256);
    sw_mpeg2 = sw_crc32_mpeg2_words(buf, 256);
    if (hw_mpeg2 != sw_mpeg2) failed_mask |= 1u << 0;

    /* 2. the article's "XOR only" is not the standard CRC-32 (this check passes when they DIFFER) */
    hw_xor_only = hw_mpeg2 ^ 0xFFFFFFFFu;
    if (hw_xor_only == sw_crc32_std((const uint8_t *)buf, sizeof buf)) failed_mask |= 1u << 1;

    /* 3. reflected hardware CRC == standard CRC-32 (little-endian: words in memory = byte stream) */
    hw_std = hw_crc32_std_words(buf, 256);
    sw_std = sw_crc32_std((const uint8_t *)buf, sizeof buf);
    if (hw_std != sw_std) failed_mask |= 1u << 2;
    uint32_t w[3];
    memcpy(w, check_str, sizeof w);
    if (hw_crc32_std_words(w, 3) != sw_crc32_std((const uint8_t *)check_str, sizeof check_str))
        failed_mask |= 1u << 2;
    /* CRC-32 of "123456789" is 0xCBF43926 (software reference, whole bytes) */
    if (sw_crc32_std((const uint8_t *)"123456789", 9) != 0xCBF43926u) failed_mask |= 1u << 2;

    /* 4. streaming: two blocks, no reset in between; reading DR in the middle must not disturb it */
    CRC->CR = CRC_CR_RESET;
    for (int i = 0; i < 128; i++) CRC->DR = buf[i];
    volatile uint32_t mid = CRC->DR;       /* snapshot, do NOT reset */
    (void)mid;
    for (int i = 128; i < 256; i++) CRC->DR = buf[i];
    if (CRC->DR != hw_mpeg2) failed_mask |= 1u << 3;

    /* IDR is a free byte of storage, not part of the calculation */
    CRC->IDR = 0xA5;
    if (CRC->IDR != 0xA5 || CRC->DR != hw_mpeg2) failed_mask |= 1u << 4;

    for (;;) {
        if (failed_mask == 0) led_blink(1, 100);
        else { led_on(); delay_ms(1000); }
    }
}
