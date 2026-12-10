cmake_minimum_required(VERSION 3.22)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "Debug")
endif()

project(embedded-notes-examples C ASM)

set(CMSIS ${CMAKE_SOURCE_DIR}/cmsis)
set(LD_DIR ${CMAKE_SOURCE_DIR}/common/ld)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
if(NOT EXISTS ${CMSIS}/core-include/core_cm4.h)
  message(FATAL_ERROR "CMSIS headers missing: run tools/fetch-cmsis.sh first")
endif()

# Supported MCUs: <TARGET> -> family, device define, startup file, CPU flags.
# Memory layout: common/ld/<target>.ld (included by common/ld/sections.ld).
set(F401_FAMILY f4)
set(F401_DEVICE STM32F401xC)
set(F401_STARTUP startup_stm32f401xc.s)
set(F411_FAMILY f4)
set(F411_DEVICE STM32F411xE)
set(F411_STARTUP startup_stm32f411xe.s)
set(F407_FAMILY f4)
set(F407_DEVICE STM32F407xx)
set(F407_STARTUP startup_stm32f407xx.s)
set(H743_FAMILY h7)
set(H743_DEVICE STM32H743xx)
set(H743_STARTUP startup_stm32h743xx.s)
set(G474_FAMILY g4)
set(G474_DEVICE STM32G474xx)
set(G474_STARTUP startup_stm32g474xx.s)
set(L476_FAMILY l4)
set(L476_DEVICE STM32L476xx)
set(L476_STARTUP startup_stm32l476xx.s)
set(U575_FAMILY u5)
set(U575_DEVICE STM32U575xx)
set(U575_STARTUP startup_stm32u575xx.s)
set(CPU_f4 -mcpu=cortex-m4  -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
set(CPU_g4 -mcpu=cortex-m4  -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
set(CPU_l4 -mcpu=cortex-m4  -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
set(CPU_h7 -mcpu=cortex-m7  -mfpu=fpv5-d16    -mfloat-abi=hard)
set(CPU_u5 -mcpu=cortex-m33 -mfpu=fpv5-sp-d16 -mfloat-abi=hard)

# add_example(<name> TARGET <F401|F411|F407|H743|G474|L476|U575> SOURCES <files...>
#             [LINKER <script>] [DEFINES <defs...>] [HAL <modules...>] [FREERTOS])
# Every example gets ST's startup file and SystemInit for its MCU, plus common/syscalls.c. LINKER replaces the default
# linker script (common/ld/<target>.ld + sections.ld) for examples that are about the linker.
# HAL (STM32F4 only) adds ST's HAL with the listed modules (e.g. HAL gpio rcc cortex i2c), for
# articles whose code uses it. FREERTOS (U575 only) builds the kernel with the Cortex-M33 port
# without TrustZone and heap_4; the example provides its own FreeRTOSConfig.h; configuration in common/hal/f4/stm32f4xx_hal_conf.h.
function(add_example name)
  cmake_parse_arguments(EX "FREERTOS" "TARGET;LINKER" "SOURCES;DEFINES;HAL" ${ARGN})
  set(fam ${${EX_TARGET}_FAMILY})
  if(NOT fam)
    message(FATAL_ERROR "${name}: unknown TARGET '${EX_TARGET}'")
  endif()
  string(TOLOWER ${EX_TARGET} tgt)
  set(gcc_dir ${CMSIS}/${fam}/Source/Templates/gcc)
  add_executable(${name} ${EX_SOURCES}
    ${CMAKE_SOURCE_DIR}/common/syscalls.c
    ${CMSIS}/${fam}/Source/Templates/system_stm32${fam}xx.c
    ${gcc_dir}/${${EX_TARGET}_STARTUP})
  target_compile_definitions(${name} PRIVATE ${${EX_TARGET}_DEVICE} ${EX_DEFINES})
  target_include_directories(${name} PRIVATE ${CMSIS}/core-include ${CMSIS}/${fam}/Include ${CMAKE_SOURCE_DIR}/common)
  target_compile_options(${name} PRIVATE ${CPU_${fam}})
  if(EX_HAL)
    if(NOT fam STREQUAL "f4")
      message(FATAL_ERROR "${name}: HAL is only set up for STM32F4")
    endif()
    set(hal ${CMSIS}/hal-f4)
    target_sources(${name} PRIVATE ${hal}/Src/stm32f4xx_hal.c)
    foreach(m IN LISTS EX_HAL)
      target_sources(${name} PRIVATE ${hal}/Src/stm32f4xx_hal_${m}.c)
    endforeach()
    target_compile_definitions(${name} PRIVATE USE_HAL_DRIVER)
    target_include_directories(${name} PRIVATE ${hal}/Inc ${CMAKE_SOURCE_DIR}/common/hal/f4)
  endif()
  if(EX_FREERTOS)
    if(NOT fam STREQUAL "u5")
      message(FATAL_ERROR "${name}: FREERTOS is only set up for STM32U5")
    endif()
    set(rtos ${CMSIS}/freertos)
    set(rtos_port ${rtos}/portable/GCC/ARM_CM33_NTZ/non_secure)
    target_sources(${name} PRIVATE ${rtos}/tasks.c ${rtos}/queue.c ${rtos}/list.c
      ${rtos}/portable/MemMang/heap_4.c ${rtos_port}/port.c ${rtos_port}/portasm.c)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${rtos}/include ${rtos_port})
  endif()
  if(EX_LINKER)
    set(ld ${CMAKE_CURRENT_SOURCE_DIR}/${EX_LINKER})
  else()
    set(ld ${LD_DIR}/${tgt}.ld)
  endif()
  target_link_options(${name} PRIVATE ${CPU_${fam}} -T${ld} -L${LD_DIR}
    -Wl,-Map=${CMAKE_BINARY_DIR}/bin/${name}.map)
  set_target_properties(${name} PROPERTIES LINK_DEPENDS ${ld})
  add_custom_command(TARGET ${name} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${name}> ${CMAKE_BINARY_DIR}/bin/${name}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${name}>)
endfunction()

file(GLOB example_dirs LIST_DIRECTORIES true ${CMAKE_SOURCE_DIR}/examples/*)
foreach(dir IN LISTS example_dirs)
  if(EXISTS ${dir}/CMakeLists.txt)
    add_subdirectory(${dir})
  endif()
endforeach()
