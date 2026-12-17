# Torn reads of a 64-bit tick counter shared with an ISR

Article: [Cortex-M: Torn Reads of a 64-bit Tick Counter Shared with an ISR, and Lock-Free Ways to Fix Them](https://carrese.eu/blog/articles/2026-12-11-cortex-m-64-bit-tick-counter-torn-reads/)

SysTick runs at 80 kHz and increments a `volatile uint64_t` and a hi/lo pair of 32-bit words.
The article's boundary test re-seeds the counter 16 ticks below a 32-bit carry and polls a reader
across it, 4000 times per reader. A value that goes backwards or jumps by more than 1000 ticks is
counted as torn.

| Reader | What it is |
|---|---|
| `millis64_naive` | the article's plain `return g_ticks_ms;` (GCC emits `LDRD`) |
| `millis64_split` | low word first, then high word: the interleaving of the article's table, written out |
| `millis64_crit` | fix 1, PRIMASK critical section |
| `millis64_hilo` | fix 2, hi-lo-hi retry |

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI |
| LED (PC13) | 3 slow blinks, repeated = both fixes had zero torn reads; steady on = a fix failed |
| Debugger | `result.torn[0..3]` = naive, split, crit, hilo. Expect `split` > 0, `crit` = `hilo` = 0 |
| Status | builds in CI, not tested on hardware |

`millis64_naive` may also show zero errors on a core that restarts an interrupted `LDRD`; that
is a property of the implementation, not something to rely on (see the article). The check on the
disassembly is: `arm-none-eabi-objdump -d build/Debug/bin/tick64-torn-read.elf`.

The article's Fix 3 (`__atomic_load_8` override) is a sketch that the article itself discourages,
so it is not built here. Names differ from the article only where several `millis64()` versions
must coexist.

## Notes on the article (corrected on 2026-12-15)

The article now has both corrections below. No functional errors in the code; the two points were:

- "A timeout or a log timestamp that is wrong by exactly 2^32 ms": in the article's own table the
  torn value is 2^32 − 1 ticks ahead (`0x1_FFFF_FFFF` instead of `0x1_0000_0000`), so "about
  2^32 ms" is accurate, "exactly" is not.
- "Writing g_ticks_ms from main before the loop is fine here": the store is itself a 64-bit
  access and can be interrupted by SysTick. With the seed shown it happens to be harmless
  (the high word is already 0), but in general the re-seed needs the same protection as a read.
  The example seeds inside a PRIMASK critical section.
