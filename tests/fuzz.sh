#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Random sessions (tests/fuzz_script.py) against the host build with the address and undefined-behaviour sanitizers.
#   tests/fuzz.sh [SESSIONS] [MS]        (default 30 sessions of 20 s)
set -e
cd "$(dirname "$0")/.."
N="${1:-30}"; MS="${2:-20000}"
mkdir -p build/fuzz
[ -f firmware/gen/songs.h ] || python3 tools/make_music.py
${CC:-gcc} -g -O1 -fsanitize=address,undefined -fno-sanitize=shift-base -fno-sanitize-recover=all -fno-omit-frame-pointer -w \
    -DDINGHY_HOST -DAPP_VER='"fuzz"' -Ifirmware/src -Ifirmware/gen -o build/fuzz/drive_san firmware/src/drive.c
bad=0; s=1
while [ "$s" -le "$N" ]; do
    python3 tests/fuzz_script.py "$s" "$MS" > build/fuzz/s$s.txt
    if ! build/fuzz/drive_san build/fuzz/o build/fuzz/s$s.txt > build/fuzz/l$s.log 2>&1; then
        bad=$((bad + 1)); echo "fuzz: session $s FAILED (build/fuzz/s$s.txt, build/fuzz/l$s.log)"
        grep -E "runtime error|ERROR: AddressSanitizer|#[0-4] " build/fuzz/l$s.log | head -8
    else
        rm -f build/fuzz/s$s.txt build/fuzz/l$s.log
    fi
    s=$((s + 1))
done
rm -f build/fuzz/o.wav build/fuzz/o-*.ppm
echo "fuzz: $N sessions of $MS ms, $bad failed"
[ "$bad" -eq 0 ]
