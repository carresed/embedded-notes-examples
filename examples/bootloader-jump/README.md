# Bootloader → application jump: what to reset first

Article: [Cortex-M Bootloader to Application Jump: What to Reset When the App Crashes Only Sometimes](https://blog.carrese.eu/articles/2026-12-03-cortex-m-bootloader-to-app-jump-intermittent-crash/)

Three images for one STM32F401:

| Image | Address | What it does |
|---|---|---|
| `bootloader-jump-boot` | 0x08000000 | starts SysTick and TIM2 interrupts like a real bootloader, then jumps with the clean-up routine from the article |
| `bootloader-jump-naive` | 0x08000000 | same, but only sets VTOR and MSP before jumping (the bug) |
| `bootloader-jump-app` | 0x08020000 | checks that no interrupt is enabled or pending and SysTick is stopped (`assert_reset_like_state()` from the article) |

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI |
| Flash | the app `.bin` at 0x08020000, then one of the two bootloaders at 0x08000000 |
| LED (PC13) | 2 quick blinks = bootloader running; then even 500 ms blinking = clean hand-over. With the naive bootloader the leftover interrupts hit the app before it is ready and the LED never starts blinking |
| Status | builds in CI, not tested on hardware |

The article calls `HAL_DeInit()`. There is no HAL here, so the bootloader resets the peripherals
it used through the RCC reset registers, which is what `HAL_DeInit()` does.

With STM32CubeProgrammer (DFU: hold BOOT0, reset, release):

```sh
STM32_Programmer_CLI -c port=USB1 -w build/Debug/bin/bootloader-jump-app.bin 0x08020000
STM32_Programmer_CLI -c port=USB1 -w build/Debug/bin/bootloader-jump-boot.bin 0x08000000 -s 0x08000000
```
