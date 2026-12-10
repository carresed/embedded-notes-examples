/* STM32H743xI: .data/.bss/stack in the first 16 KB of AXI SRAM (cacheable); the next 16 KB of
 * AXI SRAM (0x24004000, the region of the article's MPU example) is reserved for the
 * .noncacheable section and made non-cacheable by the MPU. Base and size match the MPU region:
 * 16 KB, aligned to 16 KB. */
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 2048K
  RAM   (xrw) : ORIGIN = 0x24000000, LENGTH = 16K
  NC    (xrw) : ORIGIN = 0x24004000, LENGTH = 16K
}
INCLUDE sections.ld

SECTIONS
{
  .noncacheable (NOLOAD) :
  {
    *(.noncacheable)
    *(.noncacheable*)
  } >NC
}
