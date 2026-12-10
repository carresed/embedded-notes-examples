add_example(css-hse-failure TARGET F401 SOURCES main.c)
# Same program, plus a software-pended NMI after 3 s to test the handler path without touching the crystal.
add_example(css-hse-failure-nmitest TARGET F401 SOURCES main.c DEFINES CSS_TEST_SOFT_NMI)
