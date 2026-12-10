# EXTI at register level: dual-edge button with debounce

Article: [STM32 EXTI at Register Level: SYSCFG, GPIO Interrupt Mapping, and NVIC Wiring](https://blog.carrese.eu/articles/2026-06-11-stm32-exti-external-interrupt-register-level/)

PC13 routed to EXTI13 through SYSCFG, interrupt on both edges, 50 ms debounce measured with the
DWT cycle counter. The LED mirrors the button.

| | |
|---|---|
| MCU / board | STM32F401 or F411 (Nucleo-F401RE / F411RE), 16 MHz HSI |
| I/O | blue button B1 = PC13 (active low) · LED LD2 = PA5 |
| Check | LD2 is on while B1 is held; bounces shorter than 50 ms are ignored |
| Status | builds in CI, not tested on hardware |

The article's code as it is; `main()` adds the DWT setup (from the article's last section) and
the LED.
