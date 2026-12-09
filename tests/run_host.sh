#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Run firmware/src/drive.c on this computer (tests/host.c): a WAV and the screens as PNG for each script in
# tests/scripts/, plus the game's own checks (tests/game_test.c).
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host
CC="${CC:-cc}"
python3 tools/gen_tables.py > /dev/null
python3 tools/make_music.py > /dev/null
$CC -O2 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers -DDINGHY_HOST -DAPP_VER="\"${APP_VER:-$(cat VERSION 2>/dev/null || echo dev)}\"" \
    -Ifirmware/src -Ifirmware/gen -o build/host/drive firmware/src/drive.c
$CC -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wno-unused-function -Ifirmware/src -Ifirmware/gen -o build/host/game_test tests/game_test.c
build/host/game_test
for t in tests/scripts/*.txt; do
    n=$(basename "$t" .txt); build/host/drive "build/host/$n" "$t" > "build/host/$n.log" || { cat "build/host/$n.log"; exit 1; }
    tail -2 "build/host/$n.log"
done
python3 - <<'PYEOF'
from pathlib import Path
from PIL import Image
for p in sorted(Path("build/host").glob("*-*.ppm")):
    Image.open(p).resize((480, 480), Image.NEAREST).save(p.with_suffix(".png"))
    p.unlink()
    print("screen ->", p.with_suffix(".png"))
PYEOF
tools/chip_rules.sh
