/* STM32H743xI laid out like the default CubeIDE linker script: .data, .bss, heap and stack in
 * DTCM (fast for the CPU, unreachable for DMA1/DMA2). The fix from the article adds a
 * .dma_buffer section in D2 SRAM for everything a DMA1/DMA2 stream reads or writes. */
MEMORY
{
  FLASH  (rx)  : ORIGIN = 0x08000000, LENGTH = 2048K
  RAM    (xrw) : ORIGIN = 0x20000000, LENGTH = 128K   /* DTCM */
  RAM_D1 (xrw) : ORIGIN = 0x24000000, LENGTH = 512K   /* AXI SRAM */
  RAM_D2 (xrw) : ORIGIN = 0x30000000, LENGTH = 288K   /* SRAM1..3 */
  RAM_D3 (xrw) : ORIGIN = 0x38000000, LENGTH = 64K    /* SRAM4 */
}
INCLUDE sections.ld

SECTIONS
{
  .dma_buffer (NOLOAD) :
  {
    . = ALIGN(32);
    *(.dma_buffer)
    *(.dma_buffer*)
    . = ALIGN(32);
  } >RAM_D2
}
