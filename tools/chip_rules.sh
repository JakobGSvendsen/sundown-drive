#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The chip's rules, checked without the JieLi toolchain: the app compiled for a 32-bit target with no FPU and no
# libgcc (clang, rv32im as a stand-in), its undefined symbols listed: a float operation or a 64-bit division shows
# up as a call into the runtime (__adddf3, __udivdi3, ...) that the FM-1's link would not find. The real build
# (tools/build.py with the JieLi toolchain) checks again.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/rules
CLANG="${CLANG:-clang}"
$CLANG --target=riscv32-unknown-elf -march=rv32im -mabi=ilp32 -Os -ffreestanding -fno-builtin -nostdlibinc -w \
    -isystem tools/rules_inc -Ifirmware/src -Ifirmware/gen -Ifirmware/hal -DCHIP_RULES -c tools/rules_app.c -o build/rules/app.o
bad=$(llvm-nm -u build/rules/app.o 2>/dev/null || nm -u build/rules/app.o)
bad=$(echo "$bad" | grep -E "__(add|sub|mul|div|neg|cmp|eq|ne|lt|le|gt|ge|unord|fix|float|extend|trunc)(s|d|t)f|__(u)?(div|mod)di3|__(u)?divmoddi4" || true)
if [ -n "$bad" ]; then echo "chip rules: FAIL (float or 64-bit division):"; echo "$bad"; exit 1; fi
echo "chip rules: ok (no float, no 64-bit division in the app's DSP, player, game and UI)"
