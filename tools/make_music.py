#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""SUNDOWN DRIVE's three songs, written here note by note, every sample synthesized here (the instrument code is
Turbo Radio's). Writes songs/*.mod and firmware/gen/songs.h.

  tools/make_music.py
"""
import math
import random
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

RATE = 8287                       # Paula at C-2 (period 428), PAL
NOTE = {n: i for i, n in enumerate("C- C# D- D# E- F- F# G- G# A- A# B-".split())}
BASE = [856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
        428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
        214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113]


def per(name):                    # "A-2" -> period
    return BASE[(int(name[2]) - 1) * 12 + NOTE[name[:2]]]


def clip8(v):
    return max(-128, min(127, int(round(v))))


# ---- samples: (name, data bytes, volume, loop start, loop length) in bytes
def s_kick():
    out, ph = [], 0.0
    for i in range(int(RATE * 0.28)):
        t = i / RATE
        f = 45 + 140 * math.exp(-t * 28)
        ph += 2 * math.pi * f / RATE
        out.append(clip8(127 * math.sin(ph) * math.exp(-t * 9) + (40 * random.uniform(-1, 1) * math.exp(-t * 300))))
    return out


def s_snare():
    out, ph, lp = [], 0.0, 0.0
    for i in range(int(RATE * 0.22)):
        t = i / RATE
        ph += 2 * math.pi * 185 / RATE
        n = random.uniform(-1, 1)
        lp += (n - lp) * 0.6
        out.append(clip8(70 * math.sin(ph) * math.exp(-t * 30) + 110 * lp * math.exp(-t * 14)))
    return out


def s_hat():
    out, prev = [], 0.0
    for i in range(int(RATE * 0.06)):
        n = random.uniform(-1, 1)
        hp = n - prev
        prev = n
        out.append(clip8(80 * hp * math.exp(-i / RATE * 60)))
    return out


def cycle(fn, n):
    return [clip8(fn(i / n)) for i in range(n)]


def s_bass():                     # a 64-sample saw with its top rounded: C at C-1 is C2
    return cycle(lambda x: 110 * (2 * x - 1) - 30 * math.sin(2 * math.pi * x * 2), 64)


def s_lead():                     # a pulse, 25 %, 32 samples (C at C-2 is C4)
    return cycle(lambda x: 90 if x < 0.25 else -90, 32)


def s_pad():                      # two detuned saws over a long loop: a chorus inside the sample
    n = 2048
    return [clip8(55 * (2 * ((i * 4 / n) % 1) - 1) + 55 * (2 * ((i * 4.04 / n) % 1) - 1)) for i in range(n)]


def s_bell():
    out = []
    for i in range(int(RATE * 0.8)):
        t = i / RATE
        out.append(clip8(100 * math.sin(2 * math.pi * 523 * t + 2.5 * math.exp(-t * 4) * math.sin(2 * math.pi * 1308 * t)) * math.exp(-t * 3.5)))
    return out


def samples():
    random.seed(1991)
    sm = [("kick", s_kick(), 64, 0, 0), ("snare", s_snare(), 56, 0, 0), ("hat", s_hat(), 40, 0, 0)]
    b = s_bass(); sm.append(("bass saw", b, 52, 0, len(b)))
    l = s_lead(); sm.append(("lead pulse", l, 44, 0, len(l)))
    p = s_pad(); sm.append(("pad", p, 34, 0, len(p)))
    sm.append(("bell", s_bell(), 46, 0, 0))
    return sm


# ---- patterns: rows[64][4] = (period, sample, effect, param)
def empty():
    return [[(0, 0, 0, 0) for _ in range(4)] for _ in range(64)]


def put(p, row, ch, note=None, smp=0, fx=0, prm=0):
    p[row][ch] = (per(note) if note else 0, smp, fx, prm)


def drums(p, ch_k, ch_s, busy=False):
    for r in range(0, 64, 4):
        put(p, r, ch_k, "C-2", 1)
    for r in (4, 12, 20, 28, 36, 44, 52, 60):
        put(p, r, ch_s, "C-2", 2)
    for r in range(2, 64, 4):
        if p[r][ch_s] == (0, 0, 0, 0):
            put(p, r, ch_s, "C-3", 3)
    if busy:
        for r in (58, 59, 61, 62, 63):
            put(p, r, ch_s, "C-2", 2, 0xC, 20 + (r - 58) * 8)



def up(note, n=1):
    return note[:2] + str(min(3, int(note[2]) + n))


def song(title, bpm, chords_a, chords_b, hook_a, hook_b, bass_steps, kick_rows, order_name=None):
    """chords: four (root, arpeggio); hooks: (row, note, length) over 64 rows; bass_steps: (row in 16, octaves up)"""
    def bass(p, chords):
        for i, (root, _) in enumerate(chords):
            for r, o in bass_steps:
                put(p, i * 16 + r, 1, root + str(1 + o), 4)

    def beat(p, fill=False):
        for bar in range(4):
            for r in kick_rows:
                put(p, bar * 16 + r, 0, "C-2", 1)
            for r in (4, 12):
                put(p, bar * 16 + r, 3, "C-2", 2)
            for r in (2, 6, 10, 14):
                put(p, bar * 16 + r, 3, "C-3", 3)
        if fill:
            for k, r in enumerate((57, 59, 61, 62, 63)):
                put(p, r, 3, "C-2", 2, 0xC, 24 + k * 8)

    def chords_in(p, chords, ch):
        for i, (root, arp) in enumerate(chords):
            put(p, i * 16, ch, root + "2", 6, 0x0, arp)
            for r in range(1, 16):
                put(p, i * 16 + r, ch, None, 0, 0x0, arp)

    def hook(p, notes, smp, ch=2):
        for row, note, ln in notes:
            put(p, row, ch, note, smp)
            for k in range(2, ln):
                put(p, row + k, ch, None, 0, 0x4, 0x35 if k == 2 else 0)

    intro = empty()
    chords_in(intro, chords_a, 2)
    bass(intro, chords_a)
    for r in range(48, 64, 2):
        put(intro, r, 3, "C-3", 3, 0xC, 10 + (r - 48) * 3)
    put(intro, 0, 0, None, 0, 0xF, 6)
    put(intro, 0, 3, None, 0, 0xF, bpm)

    groove = empty()
    beat(groove)
    bass(groove, chords_a)
    chords_in(groove, chords_a, 2)
    verse = empty()
    beat(verse, True)
    bass(verse, chords_a)
    hook(verse, hook_a, 5)
    chorus = empty()
    beat(chorus)
    bass(chorus, chords_b)
    hook(chorus, hook_b, 5)
    chorus2 = empty()
    beat(chorus2, True)
    bass(chorus2, chords_b)
    hook(chorus2, [(r, n, ln) for r, n, ln in hook_b], 7)
    quiet = empty()
    chords_in(quiet, chords_b, 2)
    for i, (root, _) in enumerate(chords_b):
        put(quiet, i * 16, 1, root + "1", 4)
        put(quiet, i * 16 + 8, 3, up(root + "2"), 7)
    return title, [intro, groove, verse, chorus, chorus2, quiet], [0, 1, 2, 2, 3, 4, 1, 2, 3, 3, 5, 4]


MAJ, MIN, MAJ7 = 0x47, 0x37, 0x4B

SONGS = [
    ("salt_air", "SALT AIR", lambda: song(
        "SALT AIR", 118,
        [("D-", MAJ7), ("B-", MIN), ("G-", MAJ7), ("A-", MAJ)],
        [("G-", MAJ7), ("A-", MAJ), ("F#", MIN), ("B-", MIN)],
        [(0, "F#2", 6), (6, "A-2", 4), (10, "C#3", 6), (16, "B-2", 10), (28, "A-2", 4), (32, "B-2", 6), (38, "D-3", 4),
         (42, "F#3", 6), (48, "E-3", 12)],
        [(0, "D-3", 3), (3, "D-3", 3), (6, "B-2", 4), (12, "F#3", 4), (16, "E-3", 8), (24, "C#3", 8), (32, "C#3", 3),
         (35, "C#3", 3), (38, "A-2", 4), (44, "E-3", 4), (48, "D-3", 14)],
        [(0, 0), (3, 0), (6, 1), (8, 0), (11, 1), (14, 0)], (0, 7, 8))),
    ("chrome_line", "CHROME LINE", lambda: song(
        "CHROME LINE", 134,
        [("E-", MIN), ("C-", MAJ), ("D-", MAJ), ("B-", MIN)],
        [("C-", MAJ), ("D-", MAJ), ("E-", MIN), ("E-", MIN)],
        [(0, "B-2", 2), (2, "E-3", 2), (4, "B-2", 2), (8, "G-2", 6), (16, "C-3", 4), (22, "G-2", 8), (32, "A-2", 2),
         (34, "D-3", 2), (36, "A-2", 2), (40, "F#2", 6), (48, "B-2", 8), (58, "D-3", 6)],
        [(0, "E-3", 6), (8, "G-3", 8), (16, "F#3", 6), (24, "D-3", 8), (32, "E-3", 4), (36, "D-3", 4), (40, "B-2", 4),
         (44, "G-2", 4), (48, "E-3", 16)],
        [(0, 0), (2, 0), (4, 1), (6, 0), (8, 0), (10, 0), (12, 1), (14, 0)], (0, 4, 8, 12))),
    ("slow_tide", "SLOW TIDE", lambda: song(
        "SLOW TIDE", 96,
        [("F-", MAJ7), ("A-", MIN), ("A#", MAJ7), ("C-", MAJ)],
        [("D-", MIN), ("A-", MIN), ("A#", MAJ7), ("C-", MAJ)],
        [(2, "C-3", 8), (12, "A-2", 4), (18, "E-3", 10), (34, "D-3", 6), (40, "F-3", 6), (50, "E-3", 6), (56, "G-2", 8)],
        [(0, "A-2", 4), (6, "D-3", 8), (16, "C-3", 6), (24, "E-3", 8), (32, "D-3", 4), (38, "F-3", 8), (48, "G-3", 6),
         (56, "E-3", 8)],
        [(0, 0), (7, 0), (10, 1)], (0, 10))),
]


def write_mod(path, title, pats, order, sm):
    hdr = title.encode()[:20].ljust(20, b"\0")
    data = b""
    for i in range(31):
        if i < len(sm):
            name, d, vol, ls, ll = sm[i]
            if len(d) % 2: d = d + [0]
            hdr += name.encode()[:22].ljust(22, b"\0")
            hdr += struct.pack(">HBBHH", len(d) // 2, 0, vol, ls // 2, (ll // 2) if ll else 1)
            data += bytes((v & 255) for v in d)
        else:
            hdr += b"\0" * 22 + struct.pack(">HBBHH", 0, 0, 0, 0, 1)
    hdr += bytes([len(order), 127]) + bytes(order + [0] * (128 - len(order))) + b"M.K."
    pb = b""
    for p in pats:
        for row in p:
            for (prd, smp, fx, prm) in row:
                pb += bytes([(smp & 0xF0) | (prd >> 8), prd & 255, ((smp & 15) << 4) | fx, prm])
    path.write_bytes(hdr + pb + data)
    return hdr + pb + data



def main():
    sm = samples()
    (ROOT / "songs").mkdir(exist_ok=True)
    (ROOT / "firmware" / "gen").mkdir(parents=True, exist_ok=True)
    out = ["/* SPDX-License-Identifier: GPL-3.0-only */", "/* generated by tools/make_music.py: do not edit */",
           "#pragma once", "#include <stdint.h>",
           "typedef struct { const char *name; const uint8_t *data; uint32_t size; } station_t;"]
    table, total = [], 0
    for n, (stem, name, make) in enumerate(SONGS):
        title, pats, order = make()
        data = write_mod(ROOT / "songs" / (stem + ".mod"), title, pats, order, sm)
        total += len(data)
        out.append(f"static const uint8_t SONG_{n}[{len(data)}] __attribute__((aligned(4))) = {{")
        out += [",".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)]
        out.append("};")
        table.append(f'    {{"{name}", SONG_{n}, {len(data)}u}},')
        print(f"  {name:12s} {len(data):6d} B")
    out += ["static const station_t STATIONS[] = {", *table, "};", f"#define NSTATIONS {len(SONGS)}u"]
    (ROOT / "firmware" / "gen" / "songs.h").write_text("\n".join(out) + "\n")
    print(f"music: {total} B -> firmware/gen/songs.h")


if __name__ == "__main__":
    main()
