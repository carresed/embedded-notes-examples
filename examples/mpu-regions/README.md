# MPU regions: five-region layout and three caught violations

Article: [STM32 MPU Configuration: Protecting Memory Regions in Production Firmware](https://blog.carrese.eu/articles/2026-06-23-stm32-mpu-memory-protection-configuration/)

`MPU_Init_Production()` from the article programs five regions (flash, SRAM data, RTOS area,
task stack area, peripherals) with PRIVDEFENA. The program then drops to unprivileged thread
mode on a PSP inside the task region and raises three violations on purpose: a write to a
variable in the privileged-only SRAM region, a write to GPIOC, and execution of code copied into
the XN task region. `MemManage_Handler` checks CFSR/MMFAR (or the stacked PC), clears the fault,
redirects the return to a recovery function and clears CONTROL.nPRIV, so the program goes on
privileged. Nothing blocks the debugger and NRST always resets; a HardFault or an unexpected
fault status blinks fast (HardFault then resets).

| | |
|---|---|
| MCU / board | STM32F401 (Black Pill), 16 MHz HSI, Cortex-M4 MPU with 8 regions |
| Check | LED PC13: slow blink (500 ms) = three violations caught as expected; fast blink (60 ms) = unexpected result. In the debugger `results` = 3, `last_cfsr` = 0x82 (DACCVIOL, MMARVALID) or 0x01 (IACCVIOL) after the last test |
| Status | builds in CI, not tested on hardware |

## Notes on the article (corrected on 2026-12-10)

The article now has these fixes; this example uses the corrected code (ARMv7-M MPU,
PM0214 (Cortex-M4 programming manual), section "MPU region attribute and size register").

- RASR layout: XN is bit 28, AP is bits [26:24], TEX bits [21:19], S/C/B bits [18:16], SRD [15:8],
  SIZE [5:1], ENABLE bit 0. The article shifted AP by 3, TEX/C/B/S by wrong amounts and
  commented bit 0 as XN, which is the enable bit. The table masks (flash 0x00020000, SRAM
  0x000F0000, Device 0x00050000) are now computed from the real positions.
- Peripherals region is 512 MB, so SIZE = 28 (2^29 bytes), not 29; Device memory is TEX=0, C=0,
  B=1 (the article had B=0, which is Strongly-ordered).
- The flash region is RO/RO (AP = 6), as its comment says, not RW/RW.
- RBAR holds base address, VALID and region number; the memory type is in RASR.
- HFNMIENA: clear (0) = MPU off during NMI/HardFault; the article had it inverted. PRIVDEFENA clear
  means privileged code also needs explicit regions.
- Subregion example: subregions 4 and 5 of a 16 KB region at 0x20000000 are 0x20002000-0x20002FFF.

## Notes on the example

- BOARD: the article assumes 512 KB flash (F4xx/H7); the Black Pill F401xC has 256 KB. The region
  just covers more address space than exists, which is harmless. The Black Pill has 64 KB SRAM,
  so the stack at 0x20010000 is outside every region: only privileged code can use it (the
  background region from PRIVDEFENA), which is why the unprivileged code runs on its own PSP.
- The unprivileged code can use no SRAM except region 3 and no peripherals; that is why the
  tests are tiny functions and all bookkeeping happens in the (privileged) handler.
- The MemManage fault must be enabled in SCB->SHCSR, otherwise it escalates to HardFault; the
  article does not mention it.
