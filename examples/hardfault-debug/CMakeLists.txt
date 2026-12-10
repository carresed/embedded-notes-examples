# FAULT_TEST selects the fault raised on purpose after the start-up message (0 = none, the safe default).
# See the README: 1 bus fault, 2 divide by zero, 3 unaligned access, 4 undefined instruction.
add_example(hardfault-debug TARGET F401 SOURCES main.c DEFINES FAULT_TEST=0)
