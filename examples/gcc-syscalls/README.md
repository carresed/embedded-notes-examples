# Own newlib syscalls on bare metal: printf over USART1 and a bounded _sbrk

Article: [gcc-arm-none-eabi 11.3: "is not implemented and will always fail"](https://blog.carrese.eu/articles/2026-06-08-arm-gcc-syscalls-not-implemented/)

The article's Method 1: provide `_write`, `_sbrk`, `_close`, ... yourself instead of linking libnosys, so
the "is not implemented and will always fail" warnings disappear and `printf()` really outputs. The
shared `common/syscalls.c` that every other example links is removed from this target in its
`CMakeLists.txt`; without that the symbols would be defined twice.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI |
| Wiring | USB-serial adapter RX → PA9 (USART1 TX), GND; 115200 8N1 |
| Check | the heap range and two malloc results are printed, then `PASS`; the LED blinks fast. A 1 MB `malloc()` returns NULL |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The article now has the `_sbrk` fix; the explanation is kept here.

- The article's `_sbrk` initialised the heap break to `_estack`, the top of RAM, where the stack starts, and had no limit: the first `malloc()` would hand out memory above the stack (outside RAM) and later ones would run into it. The example starts at the linker symbol `end` (end of `.bss`) and refuses to go past `_estack - _Min_Stack_Size`, returning -1 with `errno = ENOMEM`. `end`, `_estack` and `_Min_Stack_Size` are defined by `common/ld/sections.ld`.
- `_exit` is also required by newlib; the article does not list it.
- The warnings of the article come from libnosys; the build here links without `--specs=nosys.specs`, so there is nothing to suppress.
- Not changed: the table says `rand()` triggers `_getpid`/`_kill`; in newlib these are mostly reached from `abort()`/`raise()`.
