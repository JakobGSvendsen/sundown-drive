/* SPDX-License-Identifier: GPL-3.0-only */
/* The sound: the music (mod_player.h) with the engine, tyres, bumps and beeps over it. Audio interrupt, integers.
 * The main loop only writes snd.* (one writer each field). */
#pragma once
#include <stdint.h>

static struct {
    volatile uint8_t music, engine;          /* volumes 0..10 */
    volatile uint16_t rpm_hz;                /* the engine's fundamental, 0: silent */
    volatile uint8_t load, rough;            /* gas down; off the road */
    volatile uint16_t beep_hz;               /* start a beep: written by the main loop, taken here */
    volatile uint16_t beep_ms;
    volatile uint8_t hit;                    /* start a bang: 1 bump, 2 crash */
} snd = {8, 6, 0, 0, 0, 0, 0, 0};

static struct {
    uint32_t ph1, ph2, inc, noise, bph, binc;
    int32_t lp, nlp, bang, bang_dec, bleft;
} sv = {0, 0, 0, 0x1234567u, 0, 0, 0, 0, 0, 0, 0};

static inline int32_t snd_clip(int32_t x)
{
    if (x > 24576) { x = 24576 + ((x - 24576) >> 2); if (x > 32767) x = 32767; }
    else if (x < -24576) { x = -24576 + ((x + 24576) >> 2); if (x < -32767) x = -32767; }
    return x;
}

static void snd_block(int32_t *lr, uint32_t n)
{
    uint32_t i, target = (uint32_t)snd.rpm_hz * 97392u;        /* 2^32 / 44100 */
    int32_t mv = snd.music * 24, ev = snd.engine * (snd.load ? 28 : 18), rough = snd.rough ? 1 : 0;
    if (snd.hit) { sv.bang = snd.hit > 1 ? 14000 : 7000; sv.bang_dec = snd.hit > 1 ? 1 : 3; snd.hit = 0; }
    if (snd.beep_hz) {
        sv.binc = (uint32_t)snd.beep_hz * 97392u;
        sv.bleft = (int32_t)snd.beep_ms * 44;
        snd.beep_hz = 0;
    }
    for (i = 0; i < n; i++) {
        int32_t e = 0, nz, fx = 0;
        sv.noise = sv.noise * 1664525u + 1013904223u;
        nz = (int32_t)(sv.noise >> 18) - 8192;
        sv.nlp += (nz - sv.nlp) >> 3;
        if ((i & 31u) == 0u) sv.inc += (uint32_t)((int32_t)((target >> 4) - (sv.inc >> 4)));   /* glide */
        if (sv.inc > 20u * 97392u) {
            sv.ph1 += sv.inc;
            sv.ph2 += (sv.inc >> 1) + (sv.inc >> 8);
            e = (int32_t)(sv.ph1 >> 19) - 4096 + (sv.ph2 & 0x80000000u ? 2600 : -2600);
            sv.lp += (e - sv.lp) >> 3;
            fx += (sv.lp * ev) >> 8;
        }
        if (rough) fx += sv.nlp >> 1;
        if (sv.bang > 0) {
            fx += (sv.nlp * sv.bang) >> 13;
            if ((i & 1u) == 0u) sv.bang -= sv.bang_dec;
        }
        if (sv.bleft > 0) {
            sv.bleft--;
            sv.bph += sv.binc;
            fx += sv.bph & 0x80000000u ? 4200 : -4200;
        }
        lr[2u * i] = snd_clip(((lr[2u * i] * mv) >> 8) + fx);
        lr[2u * i + 1u] = snd_clip(((lr[2u * i + 1u] * mv) >> 8) + fx);
    }
}
