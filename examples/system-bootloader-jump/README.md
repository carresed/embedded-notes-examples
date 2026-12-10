# Jump from the application to the STM32 system-memory bootloader

Article: [STM32 System Memory Bootloader: Flashing Firmware Without a Debugger](https://blog.carrese.eu/articles/2026-06-17-stm32-system-bootloader-uart-dfu/)

`jump_to_bootloader()` from the article, run on a Black Pill: the application blinks the LED
(PC13, 500 ms on / 500 ms off, 84 MHz clock), samples the K0 button (PA0) once per loop, and on
a press blinks 5 times fast and jumps to the ROM bootloader at 0x1FFF0000. The
`system-bootloader-jump-auto` target does the same after 5 s without a button.

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill, 25 MHz HSE) |
| Check | LED goes off and stays off after the 5 fast blinks · `dfu-util -l` / `lsusb` show 0483:df11 (USB-C cable to a PC) · or use the USART1 bootloader on PA9/PA10 (8E1) |
| Back to the application | press NRST (or power cycle) with BOOT0 low: nothing in flash or the option bytes is changed, BOOT0 is not touched |
| Status | builds in CI, not tested on hardware |

Hold K0 until the fast blinking starts (the button is read once per second). In the F401 the system memory
vector table is at 0x1FFF0000: word 0 = initial MSP, word 1 = reset handler (AN2606, STM32F401 entry).

## Notes on the article (corrected on 2026-12-10)

The article now has the fixes below. The explanation is kept here.

1. **SYSCFG clock.** Step 2 wrote `RCC->APB2ENR = 0`, which also stops the SYSCFG clock, and step 4 then wrote
   `SYSCFG->MEMRMP`. A write to a peripheral whose clock is off is lost, so the remap never happened.
   `APB2ENR` now keeps `RCC_APB2ENR_SYSCFGEN`. (`MEMRMP` MEM_MODE = 01 selects system flash, RM0368 §8.2.1.)
2. **MSP and branch.** `__set_MSP(msp)` followed by C code is only safe if the compiler keeps nothing on the stack.
   In an unoptimised build the locals (`boot_addr`) live on the stack, which has just changed, so the vector
   read returns garbage. The MSP load and `bx` are now one asm statement, both values read beforehand.
3. **GET command (host-side C snippet).** The reply to GET is ACK, N (number of following bytes minus 1), version,
   command list, ACK (AN3155). The snippet read N and printed it as the version.
4. **H7** has no `SYSCFG_MEMRMP`, so the "works on" comment no longer lists it.
5. **IWDG** cannot be disabled once started, so the checklist now says to start it after the update check
   or reload it with the longest timeout.

Notes without an article change:

* The article's prose says the application "reconfigures the system clock back to HSI", but the function does
  not. `prepare_for_bootloader()` does it: HSI as SYSCLK, PLL/HSE/CSS off, 0 wait states, peripherals reset,
  NVIC cleared, `VTOR = 0`. This is the state after a reset, which is what the ROM code was written for. PRIMASK is
  left set, as in the article; ST's own bootloader entry examples do the same.
* The option-byte section (nBOOT0 / nBOOT_SEL) is for G0/G4/L5/U5 and has no counterpart on the F401: no option
  byte is touched here. The listing uses `OB->USER`, which does not exist; the register is `FLASH->OPTR`.
* `STM32_Programmer_CLI -c port=USART1` is not a valid port name: the port is the serial device (`/dev/ttyUSB0`,
  `COM3`), with `br=115200` and even parity (the UART bootloader needs 8E1).
* Unchecked: the F1 address 0x1FFFB800 and the F4 CAN2 pins in the table; AN2606 gives them per device.
