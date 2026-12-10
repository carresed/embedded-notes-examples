/* Bootloader: sectors 0-4 of the STM32F401 (128 KB at 0x08000000). */
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 128K
  RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 64K
}
INCLUDE sections.ld
