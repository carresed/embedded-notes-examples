#!/bin/sh
# ./build.sh [Debug|Release]   fetch CMSIS if needed, then build every example into build/<preset>/bin/
set -e
cd "$(dirname "$0")"
. tools/env.sh
[ -f cmsis/core-include/core_cm4.h ] || tools/fetch-cmsis.sh
P=${1:-Debug}
cmake --preset "$P" >/dev/null
cmake --build --preset "$P"
