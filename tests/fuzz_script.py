#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""SUNDOWN DRIVE: a random session for the host build (tests/host.c script): every button (some held, for the game),
every encoder, the keys, MIDI notes, CCs, program changes, start / stop. tests/fuzz.sh runs it under the address
and undefined-behaviour sanitizers: a crash on the FM-1 is often an index out of range the host can show.
  tests/fuzz_script.py SEED MS > script.txt"""
import random
import sys
seed, ms = int(sys.argv[1]), int(sys.argv[2])
r = random.Random(seed)
t, lines, held = 50, [], set()
while t < ms:
    k = r.random()
    if k < 0.20:
        b = r.randrange(14)
        if b in (0, 1, 12, 13) and r.random() < 0.5:      # held: steering, gas, brake
            lines += [f"{t} down {b}", f"{t + r.choice([50, 300, 1500])} up {b}"]
        else:
            lines.append(f"{t} btn {b}")
    elif k < 0.45:
        lines.append(f"{t} enc {r.randrange(7)} {r.choice([-64, -20, -5, -1, 1, 1, 2, 5, 20, 64])}")
    elif k < 0.60:
        mask = 0
        for _ in range(r.randrange(5)):
            mask |= 1 << r.randrange(27)
        lines.append(f"{t} keys {mask}")
    elif k < 0.75:
        n = r.randrange(128)
        if held and r.random() < 0.5:
            n = held.pop(); lines.append(f"{t} midi 0x80 {n} 0")
        else:
            held.add(n); lines.append(f"{t} midi 0x90 {n} {r.randrange(1, 128)}")
    elif k < 0.88:
        cc = r.randrange(128)
        lines.append(f"{t} midi 0xB0 {cc} {r.randrange(128)}")
    elif k < 0.94:
        lines.append(f"{t} midi 0xC0 {r.randrange(128)} 0")
    else:
        lines.append(f"{t} midi {r.choice(['0xFA', '0xFB', '0xFC'])} 0 0")
    t += r.choice([1, 3, 10, 30, 80, 200])
lines.sort(key=lambda l: int(l.split()[0]))
print("\n".join(lines))
print(f"{ms} end")
