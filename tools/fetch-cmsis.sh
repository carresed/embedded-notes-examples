#!/bin/sh
# Download the CMSIS core headers (Arm) and the STM32 device headers, startup files and
# system files (ST) used by the examples, at fixed versions, into ./cmsis (not committed).
# Both are Apache-2.0; their LICENSE files are kept next to the sources.
set -eu
cd "$(dirname "$0")/.."
DEST=cmsis
fetch() {  # fetch <repo> <tag> <dir>: shallow clone of one tag
  [ -d "$DEST/$3" ] && return 0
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
# CMSIS_5 is large: keep only the core headers.
if [ -d "$DEST/core/CMSIS" ]; then
  mkdir -p "$DEST/core-include"
  cp -R "$DEST/core/CMSIS/Core/Include/." "$DEST/core-include/"
  cp "$DEST/core/LICENSE.txt" "$DEST/core-include/"
  rm -rf "$DEST/core"
fi
echo "CMSIS ready in $DEST/"
