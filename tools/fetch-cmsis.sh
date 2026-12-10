#!/bin/sh
# Download the CMSIS core headers (Arm), the STM32 device headers, startup files and system
# files (ST) and, for the examples that use it, ST's STM32F4 HAL, at fixed versions, into
# ./cmsis (not committed). CMSIS is Apache-2.0, the HAL BSD-3-Clause; their LICENSE files are
# kept next to the sources.
set -eu
cd "$(dirname "$0")/.."
DEST=cmsis
fetch() {  # fetch <repo> <tag> <dir>: shallow clone of one tag
  [ -d "$DEST/$3" ] && return 0
  [ "$3" = core ] && [ -d "$DEST/core-include" ] && return 0   # already trimmed, see below
  echo "fetching $1 $2"
  git -c advice.detachedHead=false clone -q --depth 1 --branch "$2" "https://github.com/$1.git" "$DEST/$3"
  rm -rf "$DEST/$3/.git"
}
fetch ARM-software/CMSIS_5              5.9.0   core
fetch STMicroelectronics/cmsis-device-f4 v2.6.12 f4
fetch STMicroelectronics/cmsis-device-h7 v1.10.8 h7
fetch STMicroelectronics/cmsis-device-g4 v1.2.6  g4
fetch STMicroelectronics/cmsis-device-l4 v1.7.5  l4
fetch STMicroelectronics/cmsis-device-u5 v1.4.3  u5
fetch STMicroelectronics/stm32f4xx-hal-driver v1.8.6 hal-f4
# FreeRTOS kernel (MIT), only what the examples build: core, heap_4 and the Cortex-M33 port without TrustZone.
if [ ! -d "$DEST/freertos" ]; then
  echo "fetching FreeRTOS/FreeRTOS-Kernel V11.1.0"
  git -c advice.detachedHead=false clone -q --depth 1 --branch V11.1.0 https://github.com/FreeRTOS/FreeRTOS-Kernel.git "$DEST/freertos-src"
  mkdir -p "$DEST/freertos/portable/GCC" "$DEST/freertos/portable/MemMang"
  cp "$DEST"/freertos-src/tasks.c "$DEST"/freertos-src/queue.c "$DEST"/freertos-src/list.c "$DEST"/freertos-src/LICENSE.md "$DEST/freertos/"
  cp -R "$DEST/freertos-src/include" "$DEST/freertos/include"
  cp -R "$DEST/freertos-src/portable/GCC/ARM_CM33_NTZ" "$DEST/freertos/portable/GCC/"
  cp "$DEST/freertos-src/portable/MemMang/heap_4.c" "$DEST/freertos/portable/MemMang/"
  rm -rf "$DEST/freertos-src"
fi
# CMSIS_5 is large: keep only the core headers.
if [ -d "$DEST/core/CMSIS" ]; then
  mkdir -p "$DEST/core-include"
  cp -R "$DEST/core/CMSIS/Core/Include/." "$DEST/core-include/"
  cp "$DEST/core/LICENSE.txt" "$DEST/core-include/"
  rm -rf "$DEST/core"
fi
echo "CMSIS ready in $DEST/"
