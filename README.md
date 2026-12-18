# embedded-notes-examples

[![build](https://github.com/carresed/embedded-notes-examples/actions/workflows/build.yml/badge.svg)](https://github.com/carresed/embedded-notes-examples/actions/workflows/build.yml)

Complete, compilable programs for the code in the articles of
[Embedded Notes](https://carrese.eu/blog/), my blog about firmware problems that are badly
documented: errata, DMA and cache traps, faults, linker scripts.

An article shows the code that matters; here it is in a program you can build, flash and step
through. Each example keeps the article's code as it is and adds only what is needed to run it
(clocks, GPIO, a way to see the result), with a short README.

## Examples

| Example | Article | MCU / board | Status |
|---|---|---|---|
| [u5-stop2-freertos](examples/u5-stop2-freertos) | [STM32U5 STOP2 with FreeRTOS: Treat Wake-up Time as a Firmware Budget](https://carrese.eu/blog/articles/2026-05-28-stm32u5-stop2-freertos-wakeup-budget/) | STM32U575 · Nucleo-U575ZI-Q | builds in CI |
| [dma-circular-double-buffer](examples/dma-circular-double-buffer) | [STM32 DMA Circular Mode with Double Buffering: The Pattern That Prevents Data Loss](https://carrese.eu/blog/articles/2026-05-29-stm32-dma-circular-double-buffer/) | STM32F401 · Black Pill | builds in CI |
| [nvic-priority-grouping](examples/nvic-priority-grouping) | [STM32 NVIC Priority Grouping: Why Your Interrupt Preemption Is Not Working as Expected](https://carrese.eu/blog/articles/2026-05-30-stm32-nvic-priority-grouping/) | STM32F401 · Black Pill | builds in CI |
| [rcc-pll-f411-100mhz](examples/rcc-pll-f411-100mhz) | [RCC: PLL and flash latency](https://carrese.eu/blog/articles/2026-05-31-stm32-rcc-pll-flash-latency/) | STM32F411 · Black Pill F411 | builds in CI |
| [timer-input-capture](examples/timer-input-capture) | [STM32 Timer Input Capture: Measuring Frequency and Duty Cycle](https://carrese.eu/blog/articles/2026-06-01-stm32-timer-input-capture-frequency-duty-cycle/) | STM32F401 · Black Pill | builds in CI |
| [flash-persistent-data](examples/flash-persistent-data) | [STM32 Flash Memory: Writing, Erasing, and Managing Persistent Data at Runtime](https://carrese.eu/blog/articles/2026-06-02-stm32-flash-memory-write-erase-persistent-data/) | STM32F401 · Black Pill | builds in CI |
| [i2c-master-register](examples/i2c-master-register) | [STM32 I2C Master Mode at Register Level](https://carrese.eu/blog/articles/2026-06-03-stm32-i2c-master-register-level/) | STM32F401 · Black Pill | builds in CI |
| [usart2-ring-buffer](examples/usart2-ring-buffer) | [USART interrupt-driven ring buffer](https://carrese.eu/blog/articles/2026-06-04-stm32-usart-interrupt-ring-buffer/) | STM32F401 · Black Pill | builds in CI |
| [adc-scan-dma](examples/adc-scan-dma) | [STM32 ADC Scan Sequence with DMA: Continuous Multi-Channel Acquisition](https://carrese.eu/blog/articles/2026-06-06-stm32-adc-scan-dma-continuous-conversion/) | STM32F401 · Black Pill | builds in CI |
| [spi-master-dma](examples/spi-master-dma) | [STM32 SPI Master Mode at Register Level: Baud Rate, CPOL/CPHA, NSS and DMA](https://carrese.eu/blog/articles/2026-06-07-stm32-spi-master-register-dma/) | STM32F401 · Black Pill | builds in CI |
| [h7-adc-dma-scan](examples/h7-adc-dma-scan) | [STM32 ADC + DMA Scan Mode: Continuous Conversion on H723, H743 and U5 — Complete Guide](https://carrese.eu/blog/articles/2026-06-08-stm32-adc-dma-scan/) | STM32H743 · Nucleo-H743ZI | builds in CI |
| [gcc-syscalls](examples/gcc-syscalls) | [gcc-arm-none-eabi 11.3: "is not implemented and will always fail" — Complete Guide to Fixing Syscall Warnings on STM32](https://carrese.eu/blog/articles/2026-06-08-arm-gcc-syscalls-not-implemented/) | STM32F401 · Black Pill | builds in CI |
| [bxcan-filters](examples/bxcan-filters) | [STM32 bxCAN: Filter Configuration and Message Handling with HAL and Register-Level Access](https://carrese.eu/blog/articles/2026-06-09-stm32-bxcan-filter-config-message-handling/) | STM32F407 · STM32F4-Discovery | builds in CI |
| [tim1-pwm-deadtime](examples/tim1-pwm-deadtime) | [STM32 Advanced Timer PWM: Dead-Time Insertion and Complementary Outputs at Register Level](https://carrese.eu/blog/articles/2026-06-10-stm32-advanced-timer-pwm-deadtime-complementary/) | STM32F407 · STM32F4-Discovery | builds in CI |
| [exti-button](examples/exti-button) | [EXTI at register level](https://carrese.eu/blog/articles/2026-06-11-stm32-exti-external-interrupt-register-level/) | STM32F401 · Nucleo-F401RE | builds in CI |
| [rcc-pll-84mhz](examples/rcc-pll-84mhz) | [RCC at register level: HSE, PLL, clock switch](https://carrese.eu/blog/articles/2026-06-12-stm32-rcc-clock-config-pll-register/) | STM32F401 · Black Pill | builds in CI |
| [g4-dual-bank](examples/g4-dual-bank) | [STM32 Flash Dual Bank Mode: Enabling Bank Swap for Safe OTA Updates on G4, L4 and U5](https://carrese.eu/blog/articles/2026-06-13-stm32-dual-bank-flash-swap-ota/) | STM32G474 · NUCLEO-G474RE | builds in CI |
| [h7-dcache-dma](examples/h7-dcache-dma) | [STM32H7 D-Cache Coherency: The DMA Pitfall Every Embedded Engineer Must Understand](https://carrese.eu/blog/articles/2026-06-14-stm32h7-dcache-dma-coherency/) | STM32H743 · Nucleo-H743ZI | builds in CI |
| [iwdg-watchdog](examples/iwdg-watchdog) | [STM32 IWDG Watchdog: Silent Reset Prevention in Production Firmware](https://carrese.eu/blog/articles/2026-06-15-stm32-iwdg-watchdog-production/) | STM32F401 · Black Pill | builds in CI |
| [css-hse-failure](examples/css-hse-failure) | [STM32 Clock Security System (CSS): Detecting and Recovering from HSE Failure](https://carrese.eu/blog/articles/2026-06-16-stm32-clock-security-system-css/) | STM32F401 · Black Pill | builds in CI |
| [system-bootloader-jump](examples/system-bootloader-jump) | [STM32 System Memory Bootloader: Flashing Firmware Without a Debugger](https://carrese.eu/blog/articles/2026-06-17-stm32-system-bootloader-uart-dfu/) | STM32F401 · Black Pill | builds in CI |
| [fpu-config](examples/fpu-config) | [STM32 FPU Configuration at Register Level: Enabling, Lazy Stacking, and Hard Fault Pitfalls](https://carrese.eu/blog/articles/2026-06-18-stm32-fpu-configuration-register-level/) | STM32F401 · Black Pill | builds in CI |
| [dac-dma-waveform](examples/dac-dma-waveform) | [STM32 DAC with Timer Trigger + DMA:Generating Arbitrary Waveforms Without CPU Overhead](https://carrese.eu/blog/articles/2026-06-19-stm32-dac-timer-trigger-dma-waveform/) | STM32F407 · STM32F4-Discovery | builds in CI |
| [rtc-backup-wakeup](examples/rtc-backup-wakeup) | [STM32 RTC Backup Domain: VBAT, Backup Registers, Tamper Detection, and Wake-Up from Low-Power Modes](https://carrese.eu/blog/articles/2026-06-20-stm32-rtc-backup-domain-tamper-wakeup/) | STM32L476 · Nucleo-L476RG | builds in CI |
| [flash-option-bytes](examples/flash-option-bytes) | [STM32 Flash Option Bytes: RDP Levels, BOR Configuration, Boot Modes, and OTP Programming at Register Level](https://carrese.eu/blog/articles/2026-06-21-stm32-flash-option-bytes-rdp-otp/) | STM32F401 · Black Pill | builds in CI |
| [hardfault-debug](examples/hardfault-debug) | [STM32 HardFault debugging — reading Cortex-M fault registers without a debugger](https://carrese.eu/blog/articles/2026-06-22-stm32-hardfault-debug-register-level/) | STM32F401 · Black Pill | builds in CI |
| [mpu-regions](examples/mpu-regions) | [STM32 MPU Configuration: Protecting Memory Regions in Production Firmware](https://carrese.eu/blog/articles/2026-06-23-stm32-mpu-memory-protection-configuration/) | STM32F401 · Black Pill | builds in CI |
| [g4-i2c-error-handling](examples/g4-i2c-error-handling) | [STM32 I2C Master Mode: Register-Level Configuration and Error Handling](https://carrese.eu/blog/articles/2026-06-25-stm32-i2c-master-register-error-handling/) | STM32G474 · NUCLEO-G474RE | builds in CI |
| [g4-pvd](examples/g4-pvd) | [STM32 PVD (Programmable Voltage Detector): Replacing External Supervisor ICs with On-Chip Brownout Detection](https://carrese.eu/blog/articles/2026-06-27-stm32-pvd-programmable-voltage-detector/) | STM32G474 · NUCLEO-G474RE | builds in CI |
| [spi-full-duplex](examples/spi-full-duplex) | [STM32 SPI Master Full-Duplex: Register-Level Configuration](https://carrese.eu/blog/articles/2026-07-02-stm32-spi-register-master-full-duplex/) | STM32F401 · Black Pill | builds in CI |
| [usart1-irq-ring](examples/usart1-irq-ring) | [USART interrupts at register level](https://carrese.eu/blog/articles/2026-07-04-stm32-usart-interrupt-register-level/) | STM32F401 · Black Pill | builds in CI |
| [crc-peripheral](examples/crc-peripheral) | [STM32 CRC Peripheral: Hardware Checksum for Data Integrity, Bootloader Verification, and Communication](https://carrese.eu/blog/articles/2026-07-06-stm32-crc-peripheral-hardware-checksum/) | STM32F401 · Black Pill | builds in CI |
| [uart-dma-idle](examples/uart-dma-idle) | [UART reception with DMA and IDLE line detection](https://carrese.eu/blog/articles/2026-12-01-stm32-uart-dma-idle-line-variable-length/) | STM32F401 · Black Pill | builds in CI |
| [h7-dma-dtcm](examples/h7-dma-dtcm) | [STM32H7 DMA buffers in DTCM](https://carrese.eu/blog/articles/2026-12-02-stm32h7-dma-dtcm-buffers-linker-script/) | STM32H743 · Nucleo-H743ZI | builds in CI |
| [bootloader-jump](examples/bootloader-jump) | [Bootloader to application jump: what to reset](https://carrese.eu/blog/articles/2026-12-03-cortex-m-bootloader-to-app-jump-intermittent-crash/) | STM32F401 · Black Pill | builds in CI |
| [unaligned-ldrd](examples/unaligned-ldrd) | [Unaligned access faults: LDRD and packed structs](https://carrese.eu/blog/articles/2026-12-04-cortex-m-unaligned-access-ldrd-packed-struct-fault/) | STM32F401 · Black Pill | builds in CI |
| [i2c-busy-recovery](examples/i2c-busy-recovery) | [I2C BUSY flag stuck high: bus recovery](https://carrese.eu/blog/articles/2026-12-10-stm32-i2c-busy-flag-stuck-bus-recovery/) | STM32F401 · Black Pill | builds in CI |
| [tick64-torn-read](examples/tick64-torn-read) | [Cortex-M: Torn Reads of a 64-bit Tick Counter Shared with an ISR, and Lock-Free Ways to Fix Them](https://carrese.eu/blog/articles/2026-12-11-cortex-m-64-bit-tick-counter-torn-reads/) | STM32F401 · Black Pill | builds in CI |
| [newlib-locks](examples/newlib-locks) | [FreeRTOS + newlib: printf and malloc from Several Tasks Corrupt the Heap — Locks, Reentrancy and Fixes](https://carrese.eu/blog/articles/2026-12-13-freertos-newlib-malloc-printf-heap-corruption/) | STM32U575 · Nucleo-U575ZI-Q | builds in CI |
| [l4-iwdg-stop-freeze](examples/l4-iwdg-stop-freeze) | [STM32L4: IWDG Resets in Stop/Standby and While Debugging — DBGMCU Freeze Bits vs FLASH_OPTR](https://carrese.eu/blog/articles/2026-12-15-stm32l4-iwdg-reset-stop-standby-debug-freeze/) | STM32L476 · Nucleo-L476RG | builds in CI |
| [pwm-preload-glitch](examples/pwm-preload-glitch) | [STM32 PWM Glitch When Changing Period or Duty: ARPE, OCxPE and Atomic ARR/CCR Updates](https://carrese.eu/blog/articles/2026-12-18-stm32-pwm-glitch-arr-ccr-preload/) | STM32F401 · Black Pill | builds in CI |

**Status:** *tested on hardware* means I ran it on the board listed and saw the documented result.
*Builds in CI* means it compiles cleanly for that MCU on every push but has not been run on a
board yet: treat it as a starting point and check it on your hardware.

Articles with their own repository:
[cortex-m-fault-decoder](https://github.com/carresed/cortex-m-fault-decoder) (HardFault decoder)
and [stm32f4-bare-metal](https://github.com/carresed/stm32f4-bare-metal) (register-level STM32F401
examples with a USB console).

## Build

Needs `arm-none-eabi-gcc` with newlib, CMake ≥ 3.22 and Ninja.

```sh
./build.sh            # Debug; ./build.sh Release for -Os
```

The first run downloads the CMSIS headers at fixed versions (`tools/fetch-cmsis.sh`): Arm CMSIS 5
core headers and ST's `cmsis-device-*` packages (startup files, `system_stm32*.c`, register
definitions), both Apache-2.0. Binaries end up in `build/<Debug|Release>/bin/` as `.elf` and `.bin`.

On macOS without a toolchain on `PATH`, `tools/env.sh` uses the GCC, CMake and Ninja installed by
the STM32Cube extension for VS Code.

## Layout

```
examples/<name>/     one folder per article: main.c, CMakeLists.txt, README.md
common/ld/           one memory map per MCU + shared sections (sections.ld)
common/              small helpers shared by examples (newlib stubs, board LED)
tools/               CMSIS download, toolchain lookup
```

Supported MCUs: STM32F401, STM32F411, STM32F407, STM32G474, STM32H743, STM32L476, STM32U575. An example picks
its MCU in its `CMakeLists.txt`:

```cmake
add_example(uart-dma-idle TARGET F401 SOURCES main.c)
```

Most examples are register-level on top of CMSIS, so what the article explains is what the code
does. When an article uses ST's HAL, its example does too (`HAL gpio rcc i2c ...` in its
`CMakeLists.txt`): the STM32F4 HAL is downloaded at a fixed version like CMSIS, and its
configuration is `common/hal/f4/stm32f4xx_hal_conf.h`.

## License

MIT, see [LICENSE](LICENSE). CMSIS (Apache-2.0) and the STM32F4 HAL (BSD-3-Clause) are
downloaded at build time and keep their own licences; `common/hal/f4/stm32f4xx_hal_conf.h` is
based on ST's template and keeps ST's licence ([common/hal/f4/LICENSE.md](common/hal/f4/LICENSE.md)).
