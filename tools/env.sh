# Uses the copies installed by the VS Code STM32Cube extension when they are not already on PATH.
B="$HOME/Library/Application Support/stm32cube/bundles"
need() { command -v "$1" >/dev/null 2>&1; }
add() {
  p=$(eval "ls -d \"\$B\"/$1" 2>/dev/null | sort -V | tail -1)
  if [ -n "$p" ]; then PATH="$p:$PATH"; else echo "missing: $2 (install it, or open the project once in VS Code with STM32Cube)" >&2; fi
}
# The compiler must come with newlib (some packages, e.g. Homebrew's, ship without a C library).
has_newlib() { need arm-none-eabi-gcc && [ "$(arm-none-eabi-gcc -print-file-name=libc.a)" != libc.a ]; }
has_newlib || add "gnu-tools-for-stm32/*/bin" arm-none-eabi-gcc
need cmake || add "cmake/*/CMake.app/Contents/bin" cmake
need ninja || add "ninja/*/bin" ninja
export PATH
