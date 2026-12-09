/* SPDX-License-Identifier: GPL-3.0-only */
/* A ProTracker player in integers, for the audio interrupt: 4 channels (M.K., M!K!, FLT4, 4CHN and 15-sample
 * Soundtracker), the effects 0..F and E0..EF, and a mixer after the Amiga's Paula: 8-bit samples stepped at the PAL
 * clock / period with no interpolation (the aliasing is the sound) unless asked, volume 0..64, hard LRRL panning
 * that a width control pulls toward mono.
 *
 * The song is read where it lies (const, in flash): nothing is copied. The sequencer runs inside the mix, at the
 * tick boundaries, so it never races the sound. The main loop talks to it through mp_req (one writer each field).
 *
 * Remix hooks: a channel mask (mute), a loop lock (the current order repeats), a jump to an order, a tempo factor
 * (Q8) and a transpose (semitones), an instrument override per channel. */
#pragma once
#include <stdint.h>
#include "radio_tables.h"

#define MP_NCH 4u
#define MP_NOTE_ROWS 64u

typedef struct {
    const int8_t *data;
    uint32_t len, loop_start, loop_len;      /* bytes; loop_len <= 2: one-shot */
    uint8_t ft, vol;                         /* finetune nibble 0..15, volume 0..64 */
    char name[23];
} mp_sample_t;

typedef struct {
    const uint8_t *pat;                      /* patterns: 64 rows x 4 channels x 4 bytes each */
    uint32_t npat, nsamp;
    uint8_t song_len, restart, order[128];
    mp_sample_t s[32];                       /* 1..31; 0 unused */
    char title[21];
} mp_song_t;

typedef struct {                             /* one Paula voice */
    const int8_t *data;
    uint32_t pos, frac, inc;                 /* pos in bytes, frac and inc 16.16 */
    uint32_t end, loop_start, loop_len;
    int32_t vol;                             /* 0..64, as it sounds this tick */
    uint8_t on;
} mp_voice_t;

typedef struct {                             /* one tracker channel: the sequencer's view */
    mp_voice_t v;
    uint8_t inst, note_idx, ft, cmd, prm, ret_note;
    int32_t period, out_period, vol, tgt_period;
    uint8_t porta_speed, vib_speed, vib_depth, vib_pos, vib_wave, trem_speed, trem_depth, trem_pos, trem_wave;
    uint8_t mem_vslide, mem_porta, mem_offset, gliss, loop_row, loop_cnt, delay_tick, cut_tick, retrig;
    uint8_t override_inst;                   /* remix: 0 = as written, else this sample is played instead */
    uint8_t meter;                           /* the last note's level, decayed by the UI: a VU */
    uint32_t pending_offset;
} mp_chan_t;

typedef struct {                             /* written by the main loop, read at a tick */
    volatile int32_t jump;                   /* -1 none, else an order */
    volatile uint8_t mute;                   /* bit c: channel c silent */
    volatile uint8_t loop_lock;              /* 1: the current order plays again instead of moving on */
    volatile uint8_t paused;
    volatile uint16_t tempo_q8;              /* 256 = as written */
    volatile int8_t transpose;               /* semitones, -12..12 */
    volatile uint8_t interp;                 /* 1: linear interpolation (not what Paula does) */
    volatile int16_t width_q8;               /* 256 = hard LRRL as the Amiga, 0 = mono */
} mp_req_t;

typedef struct {
    const mp_song_t *song;
    mp_chan_t ch[MP_NCH];
    uint32_t speed, bpm, tick, row, order, next_row, next_order;
    uint32_t tick_left, tick_rem, row_samples;
    uint8_t break_pending, jump_pending, pat_delay, led_filter, ended;
    uint32_t loops;                          /* times the song wrapped */
} mp_t;

static mp_t mp;
static mp_req_t mp_req = {-1, 0, 0, 0, 256, 0, 0, 256};

/* ---- loading: parse a MOD image in memory into song (no copy of the data) */
static uint32_t mp_be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }

static int mp_load(mp_song_t *s, const uint8_t *raw, uint32_t size)
{
    uint32_t nsamp = 31, hdr, i, maxpat = 0, at;
    const uint8_t *tag;
    if (size < 600u)
        return -1;
    tag = raw + 1080;
    if (size >= 1084u && ((tag[0] == 'M' && tag[2] == 'K' && (tag[1] == '.' || tag[1] == '!') && (tag[3] == '.' || tag[3] == '!')) ||
                          (tag[0] == 'F' && tag[1] == 'L' && tag[2] == 'T' && tag[3] == '4') ||
                          (tag[0] == '4' && tag[1] == 'C' && tag[2] == 'H' && tag[3] == 'N')))
        nsamp = 31;
    else
        nsamp = 15;                          /* Soundtracker: no tag, 15 samples */
    for (i = 0; i < 20u; i++)
        s->title[i] = raw[i] >= 32u && raw[i] < 127u ? (char)raw[i] : (raw[i] ? '?' : 0);
    s->title[20] = 0;
    s->nsamp = nsamp;
    hdr = 20u + nsamp * 30u;                 /* song length, restart, 128 orders, (tag) */
    s->song_len = raw[hdr];
    s->restart = raw[hdr + 1u];
    if (s->song_len == 0u || s->song_len > 128u)
        return -2;
    if (s->restart >= s->song_len)
        s->restart = 0;
    for (i = 0; i < 128u; i++) {
        s->order[i] = raw[hdr + 2u + i];
        if (i < s->song_len && s->order[i] > maxpat)
            maxpat = s->order[i];
    }
    s->npat = maxpat + 1u;
    at = hdr + 130u + (nsamp == 31u ? 4u : 0u);
    if (at + s->npat * 1024u > size)
        return -3;
    s->pat = raw + at;
    at += s->npat * 1024u;
    for (i = 1; i <= 31u; i++) {
        mp_sample_t *m = &s->s[i];
        const uint8_t *d = raw + 20u + (i - 1u) * 30u;
        uint32_t k;
        memset(m, 0, sizeof *m);
        if (i > nsamp)
            continue;
        for (k = 0; k < 22u; k++)
            m->name[k] = d[k] >= 32u && d[k] < 127u ? (char)d[k] : (d[k] ? ' ' : 0);
        m->len = mp_be16(d + 22) * 2u;
        m->ft = d[24] & 15u;
        m->vol = d[25] > 64u ? 64u : d[25];
        m->loop_start = mp_be16(d + 26) * 2u;
        m->loop_len = mp_be16(d + 28) * 2u;
        if (nsamp == 15u)                    /* Soundtracker kept the loop start in bytes */
            m->loop_start /= 2u;
        if (at >= size)
            m->len = 0;
        else if (at + m->len > size)
            m->len = size - at;              /* a cut file: play what is there */
        m->data = (const int8_t *)(raw + at);
        at += mp_be16(d + 22) * 2u;
        if (m->loop_start >= m->len)
            m->loop_len = 0;
        else if (m->loop_start + m->loop_len > m->len)
            m->loop_len = m->len - m->loop_start;
        if (m->loop_len <= 2u)
            m->loop_len = 0;
    }
    return 0;
}

/* ---- the note's period with its finetune: the index into the table from a period as written (finetune 0) */
static uint32_t mp_note_index(int32_t period)
{
    uint32_t i, best = 0;
    int32_t bd = 1 << 30;
    for (i = 0; i < 36u; i++) {
        int32_t d = (int32_t)PT_PERIODS[0][i] - period;
        if (d < 0) d = -d;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

/* the voice's step from a period, with the transpose (2^(s/12) as an octave shift and a semitone ratio) */
static uint32_t mp_inc(int32_t period, int32_t transpose)
{
    uint32_t inc;
    int32_t oct = 0, semi = transpose;
    if (period < 28) period = 28;            /* beyond ProTracker's range: keep it sane */
    inc = PAULA_K / (uint32_t)period;
    while (semi < 0) { semi += 12; oct--; }
    while (semi >= 12) { semi -= 12; oct++; }
    if (semi)
        inc = (uint32_t)(((uint64_t)inc * SEMI_Q16[semi]) >> 16);
    if (oct > 0) inc <<= oct;
    else if (oct < 0) inc >>= -oct;
    return inc;
}

static void mp_trigger(mp_chan_t *c, uint32_t offset)
{
    const mp_sample_t *m;
    uint32_t inst = c->override_inst ? c->override_inst : c->inst;
    if (!mp.song || inst == 0u || inst > 31u)
        return;
    m = &mp.song->s[inst];
    if (!m->len) { c->v.on = 0; return; }
    c->v.data = m->data;
    c->v.loop_start = m->loop_start;
    c->v.loop_len = m->loop_len;
    c->v.end = m->loop_len ? m->loop_start + m->loop_len : m->len;
    if (offset >= m->len) {                  /* ProTracker: an offset past the end plays the loop, or nothing */
        if (!m->loop_len) { c->v.on = 0; return; }
        offset = m->loop_start;
    }
    c->v.pos = offset;
    c->v.frac = 0;
    c->v.on = 1;
    c->meter = (uint8_t)(c->vol * 4);
}

/* ---- the effects that move per tick */
static void mp_vibrato(mp_chan_t *c)
{
    int32_t d, p = c->vib_pos & 31u;
    switch (c->vib_wave & 3u) {
    case 1: d = (int32_t)(p * 8u); if (c->vib_pos >= 32u) d = 255 - d; break;   /* ramp */
    case 2: d = 255; break;                                                     /* square */
    default: d = PT_SINE[p]; break;
    }
    d = d * c->vib_depth >> 7;
    c->out_period = c->period + (c->vib_pos >= 32u ? -d : d);
    c->vib_pos = (uint8_t)((c->vib_pos + c->vib_speed) & 63u);
}

static void mp_tremolo(mp_chan_t *c)
{
    int32_t d, p = c->trem_pos & 31u, v;
    switch (c->trem_wave & 3u) {
    case 1: d = (int32_t)(p * 8u); if (c->trem_pos >= 32u) d = 255 - d; break;
    case 2: d = 255; break;
    default: d = PT_SINE[p]; break;
    }
    d = d * c->trem_depth >> 6;
    v = c->vol + (c->trem_pos >= 32u ? -d : d);
    c->v.vol = v < 0 ? 0 : v > 64 ? 64 : v;
    c->trem_pos = (uint8_t)((c->trem_pos + c->trem_speed) & 63u);
}

static void mp_vslide(mp_chan_t *c, uint8_t prm)
{
    int32_t up = prm >> 4, dn = prm & 15;
    c->vol += up ? up : -dn;
    if (c->vol < 0) c->vol = 0;
    if (c->vol > 64) c->vol = 64;
}

static void mp_toneporta(mp_chan_t *c)
{
    if (!c->tgt_period) return;
    if (c->period < c->tgt_period) {
        c->period += c->porta_speed;
        if (c->period > c->tgt_period) c->period = c->tgt_period;
    } else if (c->period > c->tgt_period) {
        c->period -= c->porta_speed;
        if (c->period < c->tgt_period) c->period = c->tgt_period;
    }
    c->out_period = c->period;
    if (c->gliss) {                          /* glissando: to the nearest semitone of the channel's finetune */
        uint32_t i = mp_note_index(c->period);
        c->out_period = PT_PERIODS[c->ft][i];
    }
}

/* ---- a row: read every channel's note and the tick-0 effects */
static void mp_row(void)
{
    const mp_song_t *s = mp.song;
    const uint8_t *r = s->pat + (uint32_t)s->order[mp.order] * 1024u + mp.row * 16u;
    uint32_t k;
    mp.next_row = mp.row + 1u;
    mp.next_order = mp.order;
    for (k = 0; k < MP_NCH; k++, r += 4) {
        mp_chan_t *c = &mp.ch[k];
        uint32_t inst = (r[0] & 0xF0u) | (r[2] >> 4), period = ((r[0] & 15u) << 8) | r[1];
        uint8_t cmd = r[2] & 15u, prm = r[3], x = prm >> 4, y = prm & 15u;
        int porta = cmd == 3u || cmd == 5u;
        c->cmd = cmd;
        c->prm = prm;
        c->out_period = c->period;
        c->v.vol = c->vol;
        c->delay_tick = 0;
        c->cut_tick = 0;
        if (inst && inst <= s->nsamp) {
            c->inst = (uint8_t)inst;
            c->vol = s->s[inst].vol;
            c->ft = s->s[inst].ft;
        }
        if (cmd == 14u && x == 5u)
            c->ft = y;                       /* E5x: finetune for this note */
        if (period) {
            uint32_t idx = mp_note_index((int32_t)period);
            c->note_idx = (uint8_t)idx;
            if (porta) {
                c->tgt_period = PT_PERIODS[c->ft][idx];
            } else {
                c->period = c->out_period = PT_PERIODS[c->ft][idx];
                if (!(c->vib_wave & 4u)) c->vib_pos = 0;
                if (!(c->trem_wave & 4u)) c->trem_pos = 0;
                if (cmd == 14u && x == 13u && y) {
                    c->delay_tick = y;       /* EDx: the note waits x ticks */
                } else {
                    uint32_t off = 0;
                    if (cmd == 9u) {
                        if (prm) c->mem_offset = prm;
                        off = (uint32_t)c->mem_offset << 8;
                    }
                    mp_trigger(c, off);
                }
            }
        }
        c->v.vol = c->vol;
        switch (cmd) {
        case 3: if (prm) c->porta_speed = prm; break;
        case 4: if (x) c->vib_speed = x; if (y) c->vib_depth = y; break;
        case 7: if (x) c->trem_speed = x; if (y) c->trem_depth = y; break;
        case 11:                             /* Bxx: to an order */
            if (!mp.break_pending) mp.next_row = 0;
            mp.next_order = prm;
            mp.jump_pending = 1;
            break;
        case 12: c->vol = prm > 64u ? 64 : prm; c->v.vol = c->vol; break;
        case 13:                             /* Dxx: the next order, row xx (BCD) */
            mp.next_row = x * 10u + y;
            if (mp.next_row > 63u) mp.next_row = 0;
            if (!mp.jump_pending) mp.next_order = mp.order + 1u;
            mp.break_pending = 1;
            break;
        case 14:
            switch (x) {
            case 0: mp.led_filter = y == 0u; break;       /* E00: the LED filter on, E01 off (ProTracker) */
            case 1: c->period -= y; if (c->period < 113) c->period = 113; c->out_period = c->period; break;
            case 2: c->period += y; if (c->period > 856) c->period = 856; c->out_period = c->period; break;
            case 3: c->gliss = y; break;
            case 4: c->vib_wave = y; break;
            case 6:                          /* E6x: pattern loop */
                if (!y) c->loop_row = (uint8_t)mp.row;
                else {
                    if (!c->loop_cnt) c->loop_cnt = y;
                    else c->loop_cnt--;
                    if (c->loop_cnt) { mp.next_row = c->loop_row; mp.next_order = mp.order; mp.break_pending = 0; mp.jump_pending = 0; }
                }
                break;
            case 7: c->trem_wave = y; break;
            case 9: c->retrig = y; break;
            case 10: mp_vslide(c, (uint8_t)(y << 4)); c->v.vol = c->vol; break;
            case 11: mp_vslide(c, y); c->v.vol = c->vol; break;
            case 12: c->cut_tick = y; if (!y) { c->vol = 0; c->v.vol = 0; } break;
            case 14: mp.pat_delay = y; break;       /* EEx: the row lasts x rows more (notes not again) */
            }
            break;
        case 15:
            if (prm == 0u) { mp.ended = 1; break; }          /* F00: ProTracker stops; the radio carries on */
            if (prm < 32u) mp.speed = prm;
            else mp.bpm = prm;
            break;
        }
    }
}

/* ---- a tick after the first: the effects that move */
static void mp_tick_fx(void)
{
    uint32_t k;
    for (k = 0; k < MP_NCH; k++) {
        mp_chan_t *c = &mp.ch[k];
        uint8_t prm = c->prm, x = prm >> 4, y = prm & 15u;
        c->out_period = c->period;
        c->v.vol = c->vol;
        switch (c->cmd) {
        case 0:
            if (prm) {                       /* arpeggio: the note, +x, +y semitones */
                uint32_t t = mp.tick % 3u, idx = c->note_idx + (t == 1u ? x : t == 2u ? y : 0u);
                if (idx > 35u) idx = 35u;
                c->out_period = PT_PERIODS[c->ft][idx];
            }
            break;
        case 1: c->period -= prm; if (c->period < 113) c->period = 113; c->out_period = c->period; break;
        case 2: c->period += prm; if (c->period > 856) c->period = 856; c->out_period = c->period; break;
        case 3: mp_toneporta(c); break;
        case 4: mp_vibrato(c); break;
        case 5: mp_toneporta(c); mp_vslide(c, prm); c->v.vol = c->vol; break;
        case 6: mp_vibrato(c); mp_vslide(c, prm); c->v.vol = c->vol; break;
        case 7: mp_tremolo(c); break;
        case 10: mp_vslide(c, prm); c->v.vol = c->vol; break;
        case 14:
            if (x == 9u && y && mp.tick % y == 0u) mp_trigger(c, 0);   /* E9x: again every x ticks */
            if (x == 12u && mp.tick == y) { c->vol = 0; c->v.vol = 0; }
            if (x == 13u && mp.tick == y) mp_trigger(c, 0);
            break;
        }
    }
}

static void mp_tick_len(void)                /* samples in a tick: 2.5 s / bpm, times the tempo factor */
{
    uint32_t d = mp.bpm * (mp_req.tempo_q8 ? mp_req.tempo_q8 : 256u), n;
    if (d < 32u * 64u) d = 32u * 64u;
    n = 28224000u + mp.tick_rem;            /* 44100 * 2.5 * 256 */
    mp.tick_left = n / d;
    mp.tick_rem = n % d;
    mp.row_samples = mp.tick_left * mp.speed;
}

static void mp_advance(void)                 /* after the last tick of a row: the next row */
{
    const mp_song_t *s = mp.song;
    int32_t j = mp_req.jump;
    if (j >= 0) {                            /* the remix's cue: always on a row boundary */
        mp_req.jump = -1;
        mp.order = (uint32_t)j % s->song_len;
        mp.row = 0;
        mp.break_pending = mp.jump_pending = 0;
        return;
    }
    mp.pat_delay = 0;
    if (mp_req.loop_lock && (mp.next_row >= 64u || mp.next_order != mp.order)) {
        mp.next_order = mp.order;            /* the loop lock: the order again from its top */
        mp.next_row = 0;
    }
    if (mp.next_row >= 64u) { mp.next_row = 0; mp.next_order = mp.order + 1u; }
    if (mp.next_order >= s->song_len) {
        mp.next_order = s->restart;
        mp.loops++;
    }
    if (mp.next_order < mp.order && !mp_req.loop_lock && !mp.break_pending)
        mp.loops++;                          /* a jump back: the song has gone round */
    mp.order = mp.next_order;
    mp.row = mp.next_row;
    mp.break_pending = mp.jump_pending = 0;
}

static void mp_tick(void)
{
    if (mp.tick == 0u) mp_row();
    else mp_tick_fx();
    if (++mp.tick >= mp.speed * (1u + mp.pat_delay)) {
        mp.tick = 0;
        mp_advance();
    }
    mp_tick_len();
}

static void mp_start(const mp_song_t *s, uint32_t order)
{
    uint32_t k;
    memset(&mp, 0, sizeof mp);
    mp.song = s;
    mp.speed = 6;
    mp.bpm = 125;
    mp.order = order < s->song_len ? order : 0u;
    for (k = 0; k < MP_NCH; k++) mp.ch[k].v.on = 0;
    mp_tick_len();
    mp.tick_left = 0;                        /* the first row at once */
}

/* ---- the mix: n frames into lr (L R L R, added to). Paula: nearest sample unless interp. Levels: a channel at
 * full volume peaks at +-8192 * 2 = 16384; two per side at full width peak at 32768 */
static int32_t mp_scratch[MP_NCH][256];

static void mp_voice_mix(mp_voice_t *v, int32_t *acc, uint32_t n, int interp)
{
    uint32_t i, pos = v->pos, frac = v->frac, inc = v->inc, end = v->end;
    int32_t vol = v->vol * 2;
    const int8_t *d = v->data;
    if (!v->on || !d || !inc) return;
    for (i = 0; i < n; i++) {
        int32_t s = d[pos];
        if (interp) {
            uint32_t nx = pos + 1u;
            int32_t s1;
            if (nx >= end) nx = v->loop_len ? v->loop_start : pos;
            s1 = d[nx];
            s += (int32_t)(((s1 - s) * (int32_t)(frac >> 1)) >> 15);
        }
        acc[i] += s * vol;
        frac += inc;
        pos += frac >> 16;
        frac &= 0xFFFFu;
        if (pos >= end) {
            if (v->loop_len) {
                while (pos >= end) pos -= v->loop_len;
            } else {
                v->on = 0;
                break;
            }
        }
    }
    v->pos = pos;
    v->frac = frac;
}

static void mp_render(int32_t *lr, uint32_t n)
{
    uint32_t done = 0, k, i;
    int32_t w = mp_req.width_q8, gh, gl;
    if (!mp.song) return;
    for (k = 0; k < MP_NCH; k++)
        for (i = 0; i < n; i++) mp_scratch[k][i] = 0;
    while (done < n) {
        uint32_t m;
        if (mp_req.paused) break;
        if (mp.tick_left == 0u) {
            mp_tick();
            for (k = 0; k < MP_NCH; k++) {
                mp_chan_t *c = &mp.ch[k];
                c->v.inc = mp_inc(c->out_period, mp_req.transpose);
            }
        }
        m = n - done;
        if (m > mp.tick_left) m = mp.tick_left;
        for (k = 0; k < MP_NCH; k++)
            if (!(mp_req.mute >> k & 1u))
                mp_voice_mix(&mp.ch[k].v, &mp_scratch[k][done], m, mp_req.interp);
            else if (mp.ch[k].v.on) {        /* muted: the voice still moves, so unmuting lands in time */
                static int32_t sink[256];
                mp_voice_mix(&mp.ch[k].v, sink, m, 0);
            }
        mp.tick_left -= m;
        done += m;
    }
    /* Paula's panning: 0 and 3 left, 1 and 2 right; width w: the far side gets (256 - w) / 2 */
    if (w < 0) w = 0;
    if (w > 256) w = 256;
    gh = 256 - (256 - w) / 2;                /* the near side */
    gl = (256 - w) / 2;                      /* the far side */
    for (i = 0; i < n; i++) {
        int32_t a = mp_scratch[0][i] + mp_scratch[3][i], b = mp_scratch[1][i] + mp_scratch[2][i];
        lr[2u * i] += (a * gh + b * gl) >> 8;
        lr[2u * i + 1u] += (b * gh + a * gl) >> 8;
    }
}
