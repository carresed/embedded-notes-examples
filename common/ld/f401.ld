/* STM32F401xC: 256 KB flash, 64 KB SRAM (also fits the F401xE) */
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 256K
  RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 64K
}
INCLUDE sections.ld
