/* STM32U575xI: 2 MB flash, 768 KB SRAM1-3 (TrustZone disabled) */
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 2048K
  RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 768K
}
INCLUDE sections.ld
