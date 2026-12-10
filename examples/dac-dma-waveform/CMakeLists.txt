add_example(dac-dma-waveform TARGET F407 SOURCES main.c DEFINES HSE_VALUE=8000000U)
target_link_libraries(dac-dma-waveform PRIVATE m)
