/*
 * Persistent data in internal flash, STM32F401 (WeAct Black Pill).
 * Article: https://blog.carrese.eu/articles/2026-06-02-stm32-flash-memory-write-erase-persistent-data/
 *
 * Register-level flash unlock / program / sector erase from the article. The data lives in
 * sector 5 (0x08020000, 128 KB), which the custom linker script f401-data-sector.ld keeps free of
 * code (code is limited to sectors 0-4). The demo is an append-only record log:
 *
 *   - each boot appends one 32-byte record (boot counter + two floats + checksum) to the first
 *     free slot; no erase is needed until the sector is full (4096 records);
 *   - when the sector is full it is erased (about 2 s with the LED on) and the log restarts;
 *   - the LED blinks (boot counter % 10 + 1) times, then pauses, forever. Press NRST: the number
 *     of blinks increases by one each time and survives power cycles.
 *
 * Variables to watch with a debugger: boot_count, slot_index, flash_status (0 = OK).
 * To start over, erase the board with the programmer (or let the log fill up).
 * Only addresses inside sector 5 are ever written or erased.
 */
#include <stdint.h>
#include <string.h>
#include "stm32f4xx.h"
#include "blackpill_led.h"

extern const uint8_t PERSIST_START[];          /* linker symbols: 0x08020000, 128 KB */
extern const uint8_t PERSIST_SIZE[];
#define DATA_ADDR   ((uint32_t)(uintptr_t)PERSIST_START)
#define DATA_SIZE   ((uint32_t)(uintptr_t)PERSIST_SIZE)
#define DATA_SECTOR 5U

typedef struct {
    uint32_t magic;       /* written last: 0xCA1B0001 */
    uint32_t counter;
    float    gain;
    float    offset;
    uint32_t checksum;    /* sum of the first four words, plus 1 */
    uint32_t reserved[3]; /* keep 0xFFFFFFFF */
} record_t;               /* 32 bytes = 8 words */
#define REC_MAGIC 0xCA1B0001u
#define REC_WORDS (sizeof(record_t) / 4)
#define REC_COUNT (DATA_SIZE / sizeof(record_t))

volatile uint32_t boot_count, slot_index, flash_status;

/* ---- Code from the article ---- */
static void flash_unlock(void)
{
    // 1. Unlock the flash controller
    FLASH->KEYR = 0x45670123;
    FLASH->KEYR = 0xCDEF89AB;

    // 2. Wait for any previous operation to complete
    while (FLASH->SR & FLASH_SR_BSY);
}

static void flash_program_word(uint32_t addr, uint32_t value)
{
    // 3. Enable programming
    FLASH->CR = (FLASH->CR & ~FLASH_CR_PSIZE) | FLASH_CR_PSIZE_1;  /* FIX: PSIZE = x32 (needs VDD 2.7-3.6 V) */
    FLASH->CR |= FLASH_CR_PG;

    // 4. Write the word (32-bit aligned address!)
    *(volatile uint32_t *)addr = value;

    // 5. Wait for completion (typically 10–50 µs per word)
    while (FLASH->SR & FLASH_SR_BSY);

    FLASH->CR &= ~FLASH_CR_PG;
}

static void flash_erase_data_sector(void)
{
    // 2. Select sector erase, pick sector number
    FLASH->CR |= FLASH_CR_SER;            // Sector erase mode
    FLASH->CR &= ~(0x78);                 // Clear SNB bits
    FLASH->CR |= (5 << 3);                // SNB = 5 (sector 5, 128 KB on F401)

    // 3. Start erase
    FLASH->CR |= FLASH_CR_STRT;

    // 4. Wait for completion (FIX: about 2 s typical for a 128 KB sector, not 50-300 ms)
    while (FLASH->SR & FLASH_SR_BSY);

    // 5. Lock (done by the caller after the sequence)
    FLASH->CR &= ~FLASH_CR_SER;
}
/* ---- End of the article's code ---- */

static void flash_lock(void) { FLASH->CR |= FLASH_CR_LOCK; }

/* Clear sticky error flags (rc_w1), return nonzero if any was set. */
static uint32_t flash_errors(void)
{
    const uint32_t m = FLASH_SR_PGSERR | FLASH_SR_PGPERR | FLASH_SR_PGAERR | FLASH_SR_WRPERR | FLASH_SR_OPERR;
    uint32_t e = FLASH->SR & m;
    FLASH->SR = m;
    return e;
}

static int in_data_sector(uint32_t addr, uint32_t len)
{
    return addr >= DATA_ADDR && len <= DATA_SIZE && addr - DATA_ADDR <= DATA_SIZE - len;
}

static uint32_t checksum_of(const record_t *r)
{
    const uint32_t *w = (const uint32_t *)r;
    return w[0] + w[1] + w[2] + w[3] + 1u;
}

static int slot_is_blank(const record_t *r)
{
    const uint32_t *w = (const uint32_t *)r;
    for (uint32_t i = 0; i < REC_WORDS; i++) if (w[i] != 0xFFFFFFFFu) return 0;
    return 1;
}

static int slot_is_valid(const record_t *r)
{
    return r->magic == REC_MAGIC && r->checksum == checksum_of(r);
}

/* Program one record into a blank slot: payload first, magic last, then verify. */
static int record_write(uint32_t index, const record_t *r)
{
    uint32_t addr = DATA_ADDR + index * sizeof(record_t);
    if (!in_data_sector(addr, sizeof(record_t))) return -1;
    const uint32_t *w = (const uint32_t *)r;
    flash_unlock();
    for (uint32_t i = 1; i < REC_WORDS; i++) flash_program_word(addr + 4 * i, w[i]);
    flash_program_word(addr, w[0]);
    flash_lock();
    if (flash_errors()) return -2;
    return memcmp((const void *)addr, r, sizeof *r) == 0 ? 0 : -3;
}

static void data_erase(void)
{
    flash_unlock();
    flash_erase_data_sector();
    flash_lock();
    flash_status = flash_errors();
}

int main(void)
{
    led_init();

    /* Find the last valid record and the first blank slot. */
    const record_t *log = (const record_t *)DATA_ADDR;
    int32_t last = -1;
    uint32_t blank = REC_COUNT;
    for (uint32_t i = 0; i < REC_COUNT; i++) {
        if (slot_is_valid(&log[i])) last = (int32_t)i;
        else if (blank == REC_COUNT && slot_is_blank(&log[i])) { blank = i; break; }
    }

    record_t rec;
    memset(&rec, 0xFF, sizeof rec);
    rec.magic   = REC_MAGIC;
    rec.counter = (last >= 0 ? log[last].counter : 0u) + 1u;
    rec.gain    = 1.0f + 0.001f * (float)(rec.counter % 100u);
    rec.offset  = -0.5f;
    rec.checksum = checksum_of(&rec);

    if (blank == REC_COUNT) {           /* sector full (or only dirty slots left): start over */
        led_on();                       /* ~2 s, the CPU stalls while the flash is erasing */
        data_erase();
        led_off();
        blank = 0;
    }
    if (flash_status == 0) flash_status = (uint32_t)(-record_write(blank, &rec));
    boot_count = rec.counter;
    slot_index = blank;

    for (;;) {
        if (flash_status) { led_on(); continue; }          /* error: LED stays on */
        led_blink(boot_count % 10u + 1u, 150);
        delay_ms(1500);
    }
}
