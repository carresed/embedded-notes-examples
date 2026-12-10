/* STM32H743xI: .data/.bss/stack in AXI SRAM (reachable by every DMA); the ADC buffer from the
 * article goes to the .sram section in D2 SRAM (SRAM1..3). DTCM is not used. */
MEMORY
{
  FLASH  (rx)  : ORIGIN = 0x08000000, LENGTH = 2048K
  RAM    (xrw) : ORIGIN = 0x24000000, LENGTH = 512K
  RAM_D2 (xrw) : ORIGIN = 0x30000000, LENGTH = 288K
}
INCLUDE sections.ld

SECTIONS
{
  .sram (NOLOAD) :
  {
    . = ALIGN(32);
    *(.sram)
    *(.sram*)
    . = ALIGN(32);
  } >RAM_D2
}
