# Two images for the same STM32F401: a bootloader at 0x08000000 and an application at 0x08020000.
add_example(bootloader-jump-boot  TARGET F401 SOURCES boot.c LINKER boot.ld)
add_example(bootloader-jump-naive TARGET F401 SOURCES boot.c LINKER boot.ld DEFINES NAIVE_JUMP)
add_example(bootloader-jump-app   TARGET F401 SOURCES app.c  LINKER app.ld
            DEFINES USER_VECT_TAB_ADDRESS VECT_TAB_OFFSET=0x00020000U)
