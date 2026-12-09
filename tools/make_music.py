#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""SUNDOWN DRIVE's three synthwave tracks, written here note by note, every instrument synthesized here. Writes
songs/*.mod (4-channel ProTracker) and firmware/gen/songs.h. Plain Python, no packages.

  tools/make_music.py
"""
import math
import random
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RATE = 16574                       # Paula at period 214 ("C-3"): every instrument is made for that note
C3, C4 = 130.813, 261.626
NOTE = {n: i for i, n in enumerate("C- C# D- D# E- F- F# G- G# A- A# B-".split())}
BASE = [856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
        428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
        214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113]


def per(name):
    return BASE[(int(name[2]) - 1) * 12 + NOTE[name[:2]]]


# ---- synthesis
def norm(x, peak=127):
    m = max(abs(v) for v in x) or 1.0
    return [int(round(v * peak / m)) for v in x]


def lowpass(x, cutoff, res=0.0, loop=False):
    """two-pole state-variable; cutoff: Hz, or a function of time. loop: run once first so the seam is silent"""
    low = band = 0.0
    out = []
    for lap in range(2 if loop else 1):
        out = []
        f = None if callable(cutoff) else 2 * math.sin(math.pi * cutoff / (2 * RATE))
        damp = 1.4 - 1.2 * res
        for i, v in enumerate(x):
            g = f if f is not None else 2 * math.sin(math.pi * cutoff(i / RATE) / (2 * RATE))
            for _ in range(2):                               # twice a sample: stays stable up high
                low += g * band
                high = v - low - damp * band
                band += g * high
            out.append(low)
    return out


def saw(phase):
    return 2.0 * (phase % 1.0) - 1.0


def stack(freqs, n, detune):
    """detuned saws, each tuned to a whole number of cycles in n samples so the loop has no click"""
    rng = random.Random(84)
    x = [0.0] * n
    for f in freqs:
        for d in detune:
            cycles = max(1, round(f * (1 + d) * n / RATE))
            ph = rng.random()
            for i in range(n):
                x[i] += saw(ph + cycles * i / n)
    return x


def kick_wave(n):
    ph, out = 0.0, []
    for i in range(n):
        t = i / RATE
        ph += (46 + 120 * math.exp(-t * 34)) / RATE
        out.append(math.tanh(2.2 * math.sin(2 * math.pi * ph)) * math.exp(-t * 11))
    return out


def s_kick():
    return norm(kick_wave(int(RATE * 0.26)))


def s_snare():                     # on top of a kick, with a big short room that is cut off: the gated snare
    rng = random.Random(1986)
    n = int(RATE * 0.27)
    noise = [rng.uniform(-1, 1) for _ in range(n)]
    body = lowpass(noise, 4200, 0.2)
    k = kick_wave(n)
    out = []
    for i in range(n):
        t = i / RATE
        room = 0.55 if t < 0.2 else 0.55 * max(0.0, 1 - (t - 0.2) / 0.05)
        out.append(body[i] * (1.5 * math.exp(-t * 28) + room) + 0.55 * math.sin(2 * math.pi * 190 * t) * math.exp(-t * 26)
                   + 0.5 * k[i])
    return norm(out)


def s_hat():
    rng = random.Random(7)
    prev, out = 0.0, []
    for i in range(int(RATE * 0.07)):
        v = rng.uniform(-1, 1)
        out.append((v - prev) * math.exp(-i / RATE * 70))
        prev = v
    return norm(out, 100)


def s_bass():                      # two saws and a sub through a filter that snaps shut
    n = int(RATE * 0.42)
    x = [saw(C3 / 2 * i / RATE) + saw(C3 / 2 * 1.007 * i / RATE) + 0.9 * math.sin(math.pi * C3 * i / RATE) for i in range(n)]
    y = lowpass(x, lambda t: 170 + 1500 * math.exp(-t * 16), 0.45)
    return norm([v * min(1.0, i / 40) * (1.0 if i < n - 900 else (n - i) / 900) for i, v in enumerate(y)])


def s_pad(third):
    n = 24576
    chord = [C3, C3 * 2 ** (third / 12), C3 * 2 ** (7 / 12), C3 * 2]
    return norm(lowpass(stack(chord, n, (-0.008, 0.0, 0.008)), 1900, 0.1, loop=True), 120)


def s_lead():                      # one steady pitch: a saw, a square and a little octave, nothing detuned
    n = 16384
    cycles = round(C4 * n / RATE)
    x = [saw(cycles * i / n) + (0.5 if (cycles * i / n) % 1 < 0.5 else -0.5) + 0.25 * saw(2 * cycles * i / n)
         for i in range(n)]
    return norm(lowpass(x, 3000, 0.2, loop=True), 120)


def s_pluck():
    n = int(RATE * 0.3)
    x = [saw(C4 * i / RATE) + (0.7 if (C4 * 1.004 * i / RATE) % 1 < 0.5 else -0.7) for i in range(n)]
    y = lowpass(x, lambda t: 400 + 3800 * math.exp(-t * 18), 0.4)
    return norm([v * math.exp(-i / RATE * 9) for i, v in enumerate(y)])


KICK, SNARE, HAT, BASS, MINOR, MAJOR, LEAD, PLUCK = range(1, 9)


def samples():
    """(name, data, volume, loop start, loop length)"""
    mi, ma, ld = s_pad(3), s_pad(4), s_lead()
    return [("kick", s_kick(), 64, 0, 0), ("gated snare", s_snare(), 54, 0, 0), ("hat", s_hat(), 24, 0, 0),
            ("pulse bass", s_bass(), 50, 0, 0), ("minor pad", mi, 30, 0, len(mi)), ("major pad", ma, 30, 0, len(ma)),
            ("wide lead", ld, 34, 0, len(ld)), ("pluck", s_pluck(), 30, 0, 0)]


# ---- patterns: rows[64][4] = (period, sample, effect, param). Channels: drums, bass, pad, lead
def empty():
    return [[(0, 0, 0, 0) for _ in range(4)] for _ in range(64)]


def put(p, row, ch, note=None, smp=0, fx=0, prm=0):
    p[row][ch] = (per(note) if note else 0, smp, fx, prm)


def drums(p, snare=True, fill=False):
    for r in range(0, 64, 4):
        back = snare and r % 8 == 4
        put(p, r, 0, "C-3", SNARE if back else KICK)
        put(p, r + 2, 0, "C-3", HAT)
    if fill:
        for k, r in enumerate((56, 58, 60, 61, 62, 63)):
            put(p, r, 0, "C-3", SNARE, 0xC, 22 + k * 8)


def bass(p, chords, steps):
    for bar, (root, _) in enumerate(chords):
        for r, high in steps:
            note = root + str(3 if high else 2)
            put(p, bar * 16 + r, 1, note, BASS)


def pad(p, chords, pump):
    """one chord a bar; pump: duck it on every beat, as if the kick were pushing it down"""
    for bar, (root, kind) in enumerate(chords):
        for beat in range(4):
            r = bar * 16 + beat * 4
            if beat == 0:
                put(p, r, 2, root + ("3" if root[0] in "CDE" else "2"), kind, 0xC if pump else 0, 8 if pump else 0)
            elif pump:
                put(p, r, 2, None, 0, 0xC, 8)
            if pump:
                put(p, r + 1, 2, None, 0, 0xC, 18)
                put(p, r + 2, 2, None, 0, 0xC, 27)
                put(p, r + 3, 2, None, 0, 0xC, 30)


def arp(p, arps, vol):
    """sixteenth plucks: four notes a bar, up and round"""
    for bar, notes in enumerate(arps):
        for r in range(16):
            put(p, bar * 16 + r, 3, notes[(0, 1, 2, 3, 2, 1)[r % 6]], PLUCK, 0xC, vol if r % 4 == 0 else vol * 2 // 3)


def melody(p, notes):
    """(row, note, rows): held at a steady pitch; the gaps answer with a quiet echo"""
    for k, (row, note, ln) in enumerate(notes):
        put(p, row, 3, note, LEAD)
        for r in range(row + 1, row + ln):
            put(p, r, 3)
        end = row + ln
        nxt = notes[k + 1][0] if k + 1 < len(notes) else 64
        if end < nxt:
            put(p, end, 3, None, 0, 0xC, 0)
        if end + 1 < nxt:
            put(p, end + 1, 3, note, LEAD, 0xC, 11)
        if end + 2 < nxt:
            put(p, end + 2, 3, None, 0, 0xC, 0)


def song(title, bpm, chords, arps, verse_tune, hook, steps):
    def part(drum=None, low=False, pump=False, top=None):
        p = empty()
        if drum:
            drums(p, snare=drum != "kick", fill=drum == "fill")
        if low:
            bass(p, chords, steps)
        pad(p, chords, pump)
        if top:
            top(p)
        return p

    intro = part(top=lambda p: arp(p, arps, 18))
    put(intro, 0, 0, None, 0, 0xF, 6)
    put(intro, 0, 1, None, 0, 0xF, bpm)
    build = part("kick", True, True, lambda p: arp(p, arps, 24))
    verse = part("full", True, True, lambda p: melody(p, verse_tune))
    chorus = part("full", True, True, lambda p: melody(p, hook))
    chorus_end = part("fill", True, True, lambda p: melody(p, hook))
    ride = part("fill", True, True, lambda p: arp(p, arps, 26))
    broken = part(low=False, top=lambda p: melody(p, verse_tune))
    return title, [intro, build, verse, chorus, chorus_end, ride, broken], [0, 1, 2, 2, 3, 4, 5, 2, 3, 4, 6, 3, 4, 5]


OCTAVES = [(0, 0), (2, 1), (4, 0), (6, 1), (8, 0), (10, 1), (12, 0), (14, 1)]
DRIVING = [(0, 0), (2, 0), (3, 0), (4, 1), (6, 0), (8, 0), (10, 0), (11, 0), (12, 1), (14, 0)]
LAZY = [(0, 0), (3, 0), (6, 1), (8, 0), (11, 0), (14, 1)]

SONGS = [
    ("neon_coast", "NEON COAST", lambda: song(
        "NEON COAST", 104,
        [("A-", MINOR), ("F-", MAJOR), ("C-", MAJOR), ("G-", MAJOR)],
        [("A-2", "C-3", "E-3", "A-3"), ("F-2", "A-2", "C-3", "F-3"), ("C-3", "E-3", "G-3", "C-3"), ("G-2", "B-2", "D-3", "G-3")],
        [(0, "E-3", 6), (8, "C-3", 4), (12, "D-3", 4), (16, "C-3", 10), (28, "A-2", 4), (32, "G-2", 6), (40, "C-3", 6),
         (48, "D-3", 12)],
        [(0, "A-3", 6), (6, "G-3", 2), (8, "E-3", 8), (16, "F-3", 6), (22, "E-3", 2), (24, "C-3", 8), (32, "E-3", 4),
         (36, "G-3", 4), (40, "C-3", 8), (48, "D-3", 6), (54, "E-3", 2), (56, "B-2", 8)],
        OCTAVES)),
    ("night_fork", "NIGHT FORK", lambda: song(
        "NIGHT FORK", 116,
        [("E-", MINOR), ("C-", MAJOR), ("G-", MAJOR), ("D-", MAJOR)],
        [("E-2", "G-2", "B-2", "E-3"), ("C-3", "E-3", "G-3", "C-3"), ("G-2", "B-2", "D-3", "G-3"), ("D-3", "F#3", "A-3", "D-3")],
        [(0, "B-2", 3), (4, "B-2", 3), (8, "D-3", 4), (12, "E-3", 4), (16, "G-3", 8), (26, "E-3", 6), (32, "D-3", 3),
         (36, "D-3", 3), (40, "B-2", 8), (48, "A-2", 4), (52, "F#2", 12)],
        [(0, "E-3", 8), (8, "B-3", 8), (16, "A-3", 4), (20, "G-3", 4), (24, "E-3", 8), (32, "G-3", 8), (40, "D-3", 4),
         (44, "G-3", 4), (48, "F#3", 12), (60, "D-3", 4)],
        DRIVING)),
    ("last_light", "LAST LIGHT", lambda: song(
        "LAST LIGHT", 92,
        [("D-", MINOR), ("A#", MAJOR), ("F-", MAJOR), ("C-", MAJOR)],
        [("D-3", "F-3", "A-3", "D-3"), ("A#2", "D-3", "F-3", "A#3"), ("F-2", "A-2", "C-3", "F-3"), ("C-3", "E-3", "G-3", "C-3")],
        [(2, "A-2", 10), (14, "D-3", 2), (18, "F-3", 12), (34, "E-3", 6), (40, "C-3", 8), (50, "D-3", 4), (56, "E-3", 8)],
        [(0, "D-3", 4), (4, "F-3", 4), (8, "A-3", 8), (16, "A#3", 6), (22, "A-3", 2), (24, "F-3", 8), (32, "A-3", 8),
         (40, "C-3", 8), (48, "G-3", 6), (54, "F-3", 4), (58, "E-3", 6)],
        LAZY)),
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
