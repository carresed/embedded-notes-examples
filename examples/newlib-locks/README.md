# FreeRTOS + newlib: malloc from several tasks needs `__malloc_lock`

Article: [FreeRTOS + newlib: printf and malloc from Several Tasks Corrupt the Heap — Locks, Reentrancy and Fixes](https://blog.carrese.eu/articles/2026-12-13-freertos-newlib-malloc-printf-heap-corruption/)

The article's stress test: two equal-priority, time-sliced tasks allocate a random block, fill it
with a task-specific pattern, yield, verify and free. `configUSE_NEWLIB_REENTRANT 1` gives each
task its own `struct _reent`; the heap itself is protected only by the `__malloc_lock` /
`__malloc_unlock` hooks. A third, higher-priority task blinks the LED and keeps the stack
high-water mark.

Three executables are built from `main.c`:

| Target | Lock |
|---|---|
| `newlib-locks` | `vTaskSuspendAll()` / `xTaskResumeAll()` |
| `newlib-locks-critical` | `taskENTER_CRITICAL()` / `taskEXIT_CRITICAL()` |
| `newlib-locks-nolock` | none: libc's empty `__malloc_lock` is linked (the bug) |

| | |
|---|---|
| MCU / board | STM32U575 (Nucleo-U575ZI-Q), 4 MHz MSIS, FreeRTOS V11.1.0 (Cortex-M33 port, `heap_4`) |
| LED (LD1, PC7) | blinks every 0.5 s while `g_heap_errors == 0`; steady on once it is non-zero |
| Debugger | `g_heap_errors` (must stay 0), `g_malloc_lock_calls` (> 0 in the two lock builds, 0 in `-nolock`), `g_stack_free_words` |
| Status | builds in CI, not tested on hardware |

The `-nolock` build is expected to fail sooner or later, either with `g_heap_errors` moving or a
HardFault inside the allocator. The race window is a few instructions wide, so a run without a
failure proves nothing. The lock builds should run indefinitely.

Checks from the article, on the map file (`build/Debug/bin/newlib-locks.map`): `__malloc_lock`
comes from `main.c.obj`, not from libc. `printf` is not used: the example has no console.

Not covered: the `__retarget_lock_*` functions (step 3 of the article). With the Arm GNU Toolchain
12.2.Rel1 newlib used here, `libc.a` and `libc_nano.a` contain no reference to them, so nothing
needs to be provided. Other toolchains may differ: use the `nm` command of the article. The
FreeRTOS config is `FreeRTOSConfig.h` in this folder (heap 24 KB for the three tasks and their
TCBs).

## Notes on the article (corrected on 2026-12-15)

The article now has this correction, and also notes that `struct _reent` is small with newlib-nano.
The code is correct. One statement about the kernel source did not match it:

- Wrong: "both functions are usable before the scheduler starts: in the kernel source
  `xTaskResumeAll()` only does scheduling work when `xSchedulerRunning` is true (single-core
  build)".
- Correct: in FreeRTOS-Kernel V11.1.0 `tasks.c` (`xTaskResumeAll()`), the `xSchedulerRunning`
  test is compiled only for SMP builds (`#if ( configNUMBER_OF_CORES > 1 )`). In a single-core
  build `xTaskResumeAll()` always runs the same code, and `vTaskSuspendAll()` /
  `xTaskResumeAll()` are safe before `vTaskStartScheduler()` because they only increment and
  decrement `uxSchedulerSuspended`, which stays balanced. The conclusion in the article holds,
  the reason given does not.

Measured here, not an error: `sizeof(struct _reent)` is 96 bytes with newlib-nano (the build
uses `nano.specs`), much less than the article's "large because it contains three FILE
structures" suggests; with full newlib it is bigger. The article does say to measure it.
