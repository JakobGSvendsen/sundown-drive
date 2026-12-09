#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Draw SUNDOWN DRIVE's sprites with code and write firmware/gen/art.h (8-bit palette indexes, 0 = see through).
All of it is made here. The header is committed, so a build needs no Pillow.

  tools/gen_art.py [--sheet FILE.png]
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parents[1] / "firmware" / "gen" / "art.h"

PAL = [(255, 0, 255), (16, 14, 22), (250, 250, 245), (120, 120, 134), (66, 66, 80),          # clear ink white grey dark
       (22, 176, 168), (12, 112, 120), (132, 232, 214), (40, 52, 84), (255, 70, 52),         # car, car dark, car light, glass, red
       (255, 186, 40), (206, 128, 28), (46, 138, 62), (26, 92, 52), (116, 182, 70),          # amber, ochre, leaf, leaf dark, leaf light
       (134, 90, 54), (90, 58, 40), (196, 96, 62), (148, 62, 52), (232, 144, 92),            # wood, wood dark, rock, rock dark, rock light
       (158, 150, 140), (108, 100, 100), (236, 206, 140), (60, 110, 190)]                    # stone, stone dark, sand, blue
(CLR, INK, WHITE, GREY, DARK, BODY, BODYD, BODYL, GLASS, RED, AMBER, OCHRE, LEAF, LEAFD, LEAFL,
 WOOD, WOODD, ROCK, ROCKD, ROCKL, STONE, STONED, SAND, BLUE) = range(24)


def canvas(w, h):
    im = Image.new("P", (w, h), CLR)
    im.putpalette([v for c in PAL for v in c] + [0] * (768 - 3 * len(PAL)))
    return im, ImageDraw.Draw(im)


def player(lean):
    """a low closed coupe from behind; lean -1 / 0 / 1 shifts the cabin as it turns"""
    im, d = canvas(76, 38)
    s = lean * 4
    d.rectangle([5, 34, 70, 37], fill=INK)                                                   # shadow
    for x in (3, 59):                                                                        # tyres
        d.rounded_rectangle([x, 24, x + 13, 36], 3, fill=INK)
        d.line([x + 4, 27, x + 4, 35], fill=DARK)
        d.line([x + 9, 27, x + 9, 35], fill=DARK)
    d.polygon([(23 + s, 1), (52 + s, 1), (63 + s // 2, 15), (12 + s // 2, 15)], fill=BODY)   # cabin
    d.line([23 + s, 1, 52 + s, 1], fill=BODYL)
    d.polygon([(25 + s, 3), (50 + s, 3), (58 + s // 2, 13), (17 + s // 2, 13)], fill=GLASS)
    d.line([28 + s, 5, 22 + s // 2, 12], fill=BLUE)
    d.line([32 + s, 5, 27 + s // 2, 11], fill=BLUE)
    d.polygon([(9, 15), (66, 15), (74, 20), (74, 30), (70, 33), (5, 33), (1, 30), (1, 20)], fill=BODY)
    d.line([10, 15, 65, 15], fill=BODYL)
    d.line([4, 18, 71, 18], fill=BODYL)
    d.rectangle([14, 12, 61, 14], fill=BODYD)                                                # a lip spoiler
    d.line([14, 12, 61, 12], fill=BODYL)
    d.rectangle([6, 20, 69, 25], fill=INK)                                                   # one dark tail band
    for x in (8, 15, 51, 58):
        d.rectangle([x, 21, x + 4, 24], fill=RED)
    d.rectangle([66, 21, 67, 24], fill=AMBER)
    d.rectangle([8, 21, 9, 21], fill=WHITE)
    d.rectangle([29, 21, 46, 25], fill=WHITE)                                                # plate
    for x in (31, 34, 37, 41, 44):
        d.line([x, 22, x, 24], fill=INK)
    d.rectangle([2, 28, 73, 31], fill=BODYD)
    d.rectangle([16, 30, 23, 32], fill=DARK)                                                 # pipes
    d.rectangle([52, 30, 59, 32], fill=DARK)
    return im


def sedan():
    im, d = canvas(40, 26)
    for x in (2, 31):
        d.rectangle([x, 18, x + 6, 25], fill=INK)
    d.polygon([(11, 1), (28, 1), (34, 10), (5, 10)], fill=BODY)
    d.polygon([(13, 3), (26, 3), (30, 9), (9, 9)], fill=GLASS)
    d.rounded_rectangle([1, 10, 38, 21], 3, fill=BODY)
    d.line([4, 11, 35, 11], fill=BODYL)
    d.rectangle([3, 14, 9, 16], fill=RED)
    d.rectangle([30, 14, 36, 16], fill=RED)
    d.rectangle([15, 14, 24, 17], fill=WHITE)
    d.rectangle([2, 19, 37, 21], fill=BODYD)
    return im


def van():
    im, d = canvas(38, 36)
    for x in (2, 30):
        d.rectangle([x, 28, x + 5, 35], fill=INK)
    d.rounded_rectangle([1, 1, 36, 31], 5, fill=BODY)
    d.line([6, 2, 31, 2], fill=BODYL)
    d.rectangle([5, 6, 32, 15], fill=GLASS)
    d.line([18, 6, 18, 28], fill=BODYD)
    d.line([8, 14, 12, 8], fill=BLUE)
    d.rectangle([3, 19, 7, 24], fill=RED)
    d.rectangle([30, 19, 34, 24], fill=RED)
    d.rectangle([22, 22, 28, 25], fill=WHITE)
    d.rectangle([2, 28, 35, 31], fill=DARK)
    return im


def truck():
    im, d = canvas(48, 52)
    for x in (3, 37):
        d.rectangle([x, 42, x + 7, 51], fill=INK)
    d.rectangle([1, 1, 46, 40], fill=STONE)
    d.rectangle([1, 1, 46, 3], fill=WHITE)
    for x in range(8, 46, 8):
        d.line([x, 5, x, 38], fill=STONED)
    d.rectangle([4, 15, 43, 25], fill=BODY)
    d.rectangle([4, 26, 43, 27], fill=BODYD)
    d.rectangle([2, 40, 45, 45], fill=DARK)
    d.rectangle([4, 41, 9, 43], fill=RED)
    d.rectangle([38, 41, 43, 43], fill=RED)
    return im


def palm():
    im, d = canvas(48, 72)
    x = 21
    for y in range(71, 20, -1):
        x = 21 + int(7 * ((71 - y) / 50) ** 2)
        d.line([x - 2, y, x + 2, y], fill=WOOD if (y // 4) % 2 else WOODD)
    cx, cy = x, 20
    for ang, ln in ((200, 24), (165, 22), (125, 18), (55, 18), (15, 22), (-20, 22), (90, 15)):
        a = math.radians(ang)
        pts = [(cx + math.cos(a) * ln * t, cy - math.sin(a) * ln * t + 11 * t * t) for t in (0, .25, .5, .75, 1)]
        for i in range(4):
            d.line([pts[i], pts[i + 1]], fill=LEAF if ang % 2 == 0 else LEAFD, width=5 - i)
        d.line([pts[0], pts[1], pts[2]], fill=LEAFL, width=1)
    for ox in (-3, 2):
        d.ellipse([cx + ox, cy, cx + ox + 4, cy + 4], fill=WOODD)
    return im


def pine():
    im, d = canvas(32, 56)
    d.rectangle([14, 44, 17, 55], fill=WOODD)
    for top, bot, half in ((1, 20, 9), (11, 33, 12), (22, 47, 15)):
        d.polygon([(16, top), (16 + half, bot), (16 - half, bot)], fill=LEAFD)
        d.polygon([(16, top), (16, bot - 2), (16 - half + 2, bot - 1)], fill=LEAF)
    return im


def cactus():
    im, d = canvas(26, 44)
    d.rounded_rectangle([10, 2, 16, 43], 3, fill=LEAF)
    d.rounded_rectangle([1, 12, 6, 26], 2, fill=LEAF)
    d.rectangle([4, 22, 10, 26], fill=LEAF)
    d.rounded_rectangle([20, 8, 24, 21], 2, fill=LEAF)
    d.rectangle([16, 18, 22, 21], fill=LEAF)
    for x in (11, 2, 21):
        d.line([x, 14 if x != 11 else 4, x, 20 if x != 11 else 40], fill=LEAFL)
    d.line([15, 4, 15, 41], fill=LEAFD)
    return im


def rock():
    im, d = canvas(48, 28)
    d.polygon([(1, 27), (6, 14), (16, 4), (26, 9), (33, 2), (42, 12), (47, 27)], fill=ROCK)
    d.polygon([(16, 4), (26, 9), (22, 27), (14, 27)], fill=ROCKD)
    d.polygon([(33, 2), (42, 12), (47, 27), (36, 27)], fill=ROCKD)
    d.line([6, 14, 16, 4], fill=ROCKL)
    d.line([26, 9, 33, 2], fill=ROCKL)
    return im


def pillar():
    im, d = canvas(34, 64)
    d.polygon([(2, 63), (7, 36), (6, 18), (10, 3), (24, 1), (27, 20), (25, 34), (32, 63)], fill=ROCK)
    d.polygon([(19, 2), (24, 1), (27, 20), (25, 34), (32, 63), (22, 63), (19, 30)], fill=ROCKD)
    for y in (14, 28, 44, 54):
        d.line([7, y, 22, y + 1], fill=ROCKL)
    return im


def bush():
    im, d = canvas(36, 18)
    random.seed(7)
    for _ in range(26):
        x, y = random.randrange(2, 28), random.randrange(2, 12)
        d.ellipse([x, y, x + 7, y + 6], fill=random.choice((LEAF, LEAF, LEAFD, LEAFL)))
    d.rectangle([6, 15, 29, 17], fill=LEAFD)
    return im


def lamp():
    im, d = canvas(18, 64)
    d.rectangle([3, 4, 5, 63], fill=GREY)
    d.rectangle([3, 4, 14, 5], fill=GREY)
    d.rectangle([12, 6, 17, 9], fill=AMBER)
    d.rectangle([13, 10, 16, 10], fill=WHITE)
    return im


def arrows():
    """the board at the fork: two ways"""
    im, d = canvas(52, 40)
    for x in (8, 42):
        d.rectangle([x, 24, x + 2, 39], fill=GREY)
    d.rectangle([0, 0, 51, 25], fill=WHITE)
    d.rectangle([2, 2, 49, 23], fill=BLUE)
    d.polygon([(5, 13), (14, 5), (14, 10), (23, 10), (23, 16), (14, 16), (14, 21)], fill=WHITE)
    d.polygon([(46, 13), (37, 5), (37, 10), (28, 10), (28, 16), (37, 16), (37, 21)], fill=AMBER)
    return im


SPRITES = [("PLAYER_L", player(-1)), ("PLAYER", player(0)), ("PLAYER_R", player(1)), ("SEDAN", sedan()),
           ("VAN", van()), ("TRUCK", truck()), ("PALM", palm()), ("PINE", pine()), ("CACTUS", cactus()),
           ("ROCK", rock()), ("PILLAR", pillar()), ("BUSH", bush()), ("LAMP", lamp()), ("ARROWS", arrows())]


def rgb565(c):
    return ((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)


def main():
    out = ["/* SPDX-License-Identifier: GPL-3.0-only */", "/* generated by tools/gen_art.py: do not edit */",
           "#pragma once", "#include <stdint.h>", "",
           f"#define ART_NPAL {len(PAL)}",
           "static const uint16_t ART_PAL[ART_NPAL] = {" + ", ".join(f"0x{rgb565(c):04X}" for c in PAL) + "};",
           f"#define ART_BODY {BODY}      /* body, body dark, body light: repainted per car */"]
    table = []
    for i, (name, im) in enumerate(SPRITES):
        data = list(im.getdata())
        assert max(data) < len(PAL)
        out.append(f"#define SPR_{name} {i}")
        out.append(f"static const uint8_t ART_{name}[{len(data)}] = {{")
        for k in range(0, len(data), 40):
            out.append(",".join(map(str, data[k:k + 40])) + ",")
        out.append("};")
        table.append(f"    {{{im.width}, {im.height}, ART_{name}}},")
    out += ["typedef struct { uint8_t w, h; const uint8_t *px; } art_t;",
            f"static const art_t ART[{len(SPRITES)}] = {{", *table, "};"]
    OUT.write_text("\n".join(out) + "\n")
    print("art ->", OUT)
    if "--sheet" in sys.argv:
        sheet = Image.new("RGB", (520, 240), (90, 150, 190))
        x = y = 4
        for name, im in SPRITES:
            if x + im.width > 516:
                x, y = 4, y + 80
            rgba = im.convert("RGBA")
            rgba.putdata([(0, 0, 0, 0) if p == CLR else (*PAL[p], 255) for p in im.getdata()])
            sheet.paste(rgba, (x, y), rgba)
            x += im.width + 8
        sheet.resize((1560, 720), Image.NEAREST).save(sys.argv[sys.argv.index("--sheet") + 1])


if __name__ == "__main__":
    main()
