/* STM32G474xE: the code is linked into Bank 1 only (256 KB at 0x08000000), so that Bank 2
 * (0x08040000..0x0807FFFF) holds no code and can be erased and programmed by the demo. */
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 256K
  RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 96K
  CCMRAM (xrw): ORIGIN = 0x10000000, LENGTH = 32K
}
INCLUDE sections.ld

/* Functions that must run from SRAM (while the flash banks are swapped): copied by main().
 * They sit after the heap/stack reservation of sections.ld; the demo does not use malloc. */
SECTIONS
{
  .ramfunc : ALIGN(4)
  {
    __ramfunc_start = .;
    *(.ramfunc*)
    . = ALIGN(4);
    __ramfunc_end = .;
  } >RAM AT> FLASH
  __ramfunc_load = LOADADDR(.ramfunc);
}
