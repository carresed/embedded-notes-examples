add_example(system-bootloader-jump TARGET F401 SOURCES main.c)
# Same program, but jumps by itself 5 s after reset (no button needed).
add_example(system-bootloader-jump-auto TARGET F401 SOURCES main.c DEFINES JUMP_AFTER_5S)
