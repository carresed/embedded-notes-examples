/* STM32F401xC/xE: code in sectors 0-4 (128 KB at 0x08000000); sector 5 (128 KB at 0x08020000) is
 * left out of the FLASH region so the linker never puts code there. It is used for persistent data
 * by the demo. Sector 5 is the last sector of the 256 KB F401xC and exists on the 512 KB F401xE. */
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 128K
  DATA  (rx)  : ORIGIN = 0x08020000, LENGTH = 128K
  RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 64K
}
PERSIST_START = ORIGIN(DATA);
PERSIST_SIZE  = LENGTH(DATA);
INCLUDE sections.ld
