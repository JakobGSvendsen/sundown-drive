/* SPDX-License-Identifier: GPL-3.0-only */
/* SUNDOWN DRIVE: the game. A pseudo-3D road against the clock: one coast stage, a fork, two ways on (pine hills or
 * red canyon), checkpoints that give time back, traffic and a roadside to stay out of. Integers only.
 * Needs RGB(), swap16() and FM1_POOL from the includer. No hardware: tests/game_test.c drives it.
 *
 * Positions: z along the road in world units (SEG_LEN a segment); x across it in 1/256 of the half road, relative to
 * the road being driven. Up to two road centres at a segment (the fork). */
#pragma once
#include <stdint.h>
#include "art.h"

#define RW 240
#define RH 160
#define HORIZON 68
#define SEG_LEN 200
#define DRAW_SEGS 80
#define ROADW 1400                  /* half the road, world units */
#define CAM_H 1000
#define PROJ 25
#define STAGE 2400                  /* segments in a stage */
#define GOAL (2 * STAGE)
#define CHECK (STAGE / 2)
#define SEP 460                     /* the fork: each road's centre, in x units */
#define FORK_A (STAGE - 220)        /* the roads begin to part */
#define FORK_B (STAGE - 60)         /* ... and are fully apart */
#define NCARS 7
#define LO_MAX 8500
#define HI_MAX 15000
#define START_MS 35000
#define BONUS_MS 22000

enum { TH_COAST, TH_PINES, TH_CANYON, NTHEMES };
enum { ST_READY, ST_DRIVE, ST_GOAL, ST_OVER };
enum { EV_CRASH = 1, EV_BUMP = 2, EV_CHECK = 4, EV_GOAL = 8, EV_OVER = 16, EV_COUNT = 32, EV_GO = 64, EV_PASS = 128 };
static const char *const STAGE_NAME[NTHEMES] = {"SUNSET COAST", "PINE HILLS", "RED CANYON"};

typedef struct { int32_t z, x, speed; uint8_t kind, col; } car_t;
static struct {
    int32_t z, x, speed, wheel, bg;          /* wheel -256..256 */
    int32_t time_ms, ready_ms, crash_ms, score, drive_ms, msg_ms;
    uint8_t state, gear, route, off, ev;     /* gear 0 low 1 high; route 0 not chosen, 1 pines, 2 canyon */
    uint32_t next_check;
    const char *msg;
    car_t car[NCARS];
} g;

/* ---- the track: sections of {segments, bend, height at its end} */
typedef struct { uint16_t len; int8_t curve; int16_t h; } sect_t;
static const sect_t T_COAST[] = {{120, 0, 0}, {160, 3, 0}, {120, 0, 900}, {200, -4, 0}, {150, 0, -500}, {180, 5, 800},
    {170, 0, 0}, {200, -3, 1300}, {160, 2, 0}, {200, -5, 400}, {180, 4, -300}, {160, 0, 0}, {400, 0, 0}};
static const sect_t T_PINES[] = {{200, 0, 0}, {180, -5, 1700}, {140, 4, 300}, {180, 0, 2200}, {200, 6, 700},
    {150, -6, 1800}, {160, 0, 0}, {220, 5, 1500}, {200, -4, -500}, {180, 3, 1100}, {190, -5, 0}, {400, 0, 0}};
static const sect_t T_CANYON[] = {{200, 0, 0}, {300, 4, -900}, {200, 0, 300}, {300, -5, -1300}, {150, 0, 0},
    {250, 6, 800}, {200, -3, -500}, {200, 2, 600}, {200, -6, 0}, {400, 0, 0}};
static int8_t tr_curve[NTHEMES][STAGE] FM1_POOL;
static int16_t tr_hill[NTHEMES][STAGE] FM1_POOL;
static uint8_t tr_sky[NTHEMES][256] FM1_POOL;    /* the far skyline's height */

static uint32_t g_seed;
static uint32_t g_rand(void) { g_seed = g_seed * 1103515245u + 12345u; return g_seed >> 8; }
static uint32_t g_hash(uint32_t v) { v *= 2654435761u; v ^= v >> 13; v *= 1274126177u; return v >> 8; }
static int32_t smooth_q8(int32_t t) { return (t * t * (768 - 2 * t)) >> 16; }   /* 0..256 -> 0..256 */

static void build_stage(uint32_t th, const sect_t *s, uint32_t n)
{
    uint32_t i = 0, k, j;
    int32_t h0 = 0;
    for (j = 0; j < n; j++) {
        for (k = 0; k < s[j].len && i < STAGE; k++, i++) {
            int32_t ramp = (int32_t)(k < 40u ? k : s[j].len - k < 40u ? s[j].len - k : 40u);
            tr_curve[th][i] = (int8_t)(s[j].curve * ramp / 40);
            tr_hill[th][i] = (int16_t)(h0 + (s[j].h - h0) * smooth_q8((int32_t)(k * 256u / s[j].len)) / 256);
        }
        h0 = s[j].h;
    }
    for (; i < STAGE; i++) { tr_curve[th][i] = 0; tr_hill[th][i] = (int16_t)h0; }
}

static void game_build(void)
{
    uint32_t th, i, k;
    build_stage(TH_COAST, T_COAST, sizeof T_COAST / sizeof T_COAST[0]);
    build_stage(TH_PINES, T_PINES, sizeof T_PINES / sizeof T_PINES[0]);
    build_stage(TH_CANYON, T_CANYON, sizeof T_CANYON / sizeof T_CANYON[0]);
    g_seed = 0x50DA0001u;
    for (th = 0; th < NTHEMES; th++) {
        int32_t h = 12, hold = 0;
        for (i = 0; i < 256u; i++) {
            if (th == TH_CANYON) {                   /* flat-topped mesas */
                if (!hold--) { hold = 8 + (int32_t)(g_rand() % 24u); h = (g_rand() & 1u) ? 6 : 16 + (int32_t)(g_rand() % 18u); }
            } else {
                h += (int32_t)(g_rand() % 7u) - 3;
                if (h < (th == TH_COAST ? 0 : 14)) h = th == TH_COAST ? 0 : 14;
                if (h > (th == TH_COAST ? 14 : 40)) h = th == TH_COAST ? 14 : 40;
            }
            tr_sky[th][i] = (uint8_t)h;
        }
        for (k = 0; k < 2u; k++)
            for (i = 0; i < 256u; i++)
                tr_sky[th][i] = (uint8_t)((tr_sky[th][i] + tr_sky[th][(i + 1u) & 255u] + tr_sky[th][(i + 255u) & 255u]) / 3u);
    }
}

/* the theme at segment s, for a route (0: not chosen yet: the side the car is on) */
static uint32_t theme_at(int32_t s)
{
    if (s < STAGE) return TH_COAST;
    if (g.route) return g.route;
    return g.x < 0 ? TH_PINES : TH_CANYON;
}
static int32_t curve_at(int32_t s)
{
    uint32_t th = theme_at(s);
    int32_t i = s < STAGE ? s : s - STAGE;
    return i < 0 || i >= STAGE ? 0 : tr_curve[th][i];
}
static int32_t hill_at(int32_t s)
{
    uint32_t th = theme_at(s);
    int32_t i = s < STAGE ? s : s - STAGE;
    return i < 0 || i >= STAGE ? 0 : tr_hill[th][i];
}
/* the road centres at segment s, in x units; returns how many */
static uint32_t roads_at(int32_t s, int32_t *c)
{
    c[0] = 0;
    if (s < FORK_A) return 1;
    if (!g.route) {
        int32_t sep = s >= FORK_B ? SEP : SEP * smooth_q8((s - FORK_A) * 256 / (FORK_B - FORK_A)) / 256;
        if (sep < 8) return 1;
        c[0] = -sep;
        c[1] = sep;
        return 2;
    }
    if (s >= STAGE && s < STAGE + 100) {     /* the road not taken swings away */
        int32_t side = g.route == TH_PINES ? -1 : 1;
        c[1] = -side * (2 * SEP + (s - STAGE) * 14);
        return 2;
    }
    return 1;
}
static int in_fork_zone(int32_t s) { return s >= FORK_A - 100 && s < STAGE + 120; }

/* ---- the roadside: what stands beside segment s on side (-1 / +1); returns the sprite or -1 */
static int32_t scenery_at(int32_t s, int32_t side, int32_t *x)
{
    static const uint8_t SET[NTHEMES][4] = {{SPR_PALM, SPR_PALM, SPR_BUSH, SPR_LAMP},
                                            {SPR_PINE, SPR_PINE, SPR_PINE, SPR_BUSH},
                                            {SPR_CACTUS, SPR_ROCK, SPR_PILLAR, SPR_ROCK}};
    uint32_t h, th;
    if (s == FORK_A - 60) { *x = side * 400; return SPR_ARROWS; }
    if (s % 5 || in_fork_zone(s) || s % CHECK < 10 || s < 20) return -1;
    h = g_hash((uint32_t)s * 2u + (side > 0));
    if ((h & 3u) == 0u) return -1;
    th = theme_at(s);
    *x = side * (360 + (int32_t)((h >> 4) % (th == TH_COAST && side > 0 ? 90u : 420u)));   /* the sea is to the right */
    return SET[th][(h >> 2) & 3u];
}

/* ---- the game */
static void car_place(car_t *c, int32_t z)
{
    static const int16_t LANE[3] = {-165, 0, 165};
    c->z = z;
    c->x = LANE[g_rand() % 3u];
    c->kind = (uint8_t)(g_rand() % 5u);
    c->kind = (uint8_t)(c->kind < 3u ? SPR_SEDAN : c->kind == 3u ? SPR_VAN : SPR_TRUCK);
    c->col = (uint8_t)(g_rand() % 5u);
    c->speed = (c->kind == SPR_TRUCK ? 3500 : 4500) + (int32_t)(g_rand() % 2500u);
}

static void game_reset(void)
{
    uint32_t i;
    memset(&g, 0, sizeof g);
    g_seed = 0xC0A57001u;
    g.time_ms = START_MS;
    g.ready_ms = 3000;
    g.next_check = CHECK;
    for (i = 0; i < NCARS; i++) car_place(&g.car[i], (int32_t)(40u + i * 26u) * SEG_LEN);
}

static void say_game(const char *s, int32_t ms) { g.msg = s; g.msg_ms = ms; }

static void crash(int32_t ms)
{
    g.crash_ms = ms;
    g.ev |= EV_CRASH;
    say_game("CRASH!", ms);
}

/* dt ms; steer -256..256 */
static void game_step(int32_t dt, int32_t steer, int gas, int brake)
{
    int32_t seg, c[2], nc, k, best, maxs, before, i;
    if (dt > 60) dt = 60;
    if (g.msg_ms > 0) g.msg_ms -= dt;
    if (g.state == ST_READY) {
        int32_t was = (g.ready_ms + 999) / 1000;
        g.ready_ms -= dt;
        if (g.ready_ms <= 0) { g.state = ST_DRIVE; g.ev |= EV_GO; say_game("GO!", 900); }
        else if ((g.ready_ms + 999) / 1000 != was) g.ev |= EV_COUNT;
        return;
    }
    if (g.state != ST_DRIVE) { gas = 0; brake = g.state == ST_OVER; }
    if (g.crash_ms > 0) { g.crash_ms -= dt; gas = 0; brake = 1; steer = 0; }
    g.wheel = steer < -256 ? -256 : steer > 256 ? 256 : steer;
    seg = g.z / SEG_LEN;
    nc = (int32_t)roads_at(seg, c);
    best = g.x - c[0];
    for (k = 1; k < nc; k++)
        if ((g.x - c[k]) * (g.x - c[k]) < best * best) best = g.x - c[k];
    g.off = (uint8_t)(best < -290 || best > 290);

    maxs = g.gear ? HI_MAX : LO_MAX;
    if (g.off && maxs > 5000) maxs = 5000;
    if (gas) {
        int32_t a = !g.gear ? 6500 : g.speed < 6000 ? 2600 : 4200;   /* high gear pulls badly from low down */
        if (g.speed < maxs) { g.speed += a * dt / 1000; if (g.speed > maxs) g.speed = maxs; }
    } else if (!brake) g.speed -= 2500 * dt / 1000;
    if (brake) g.speed -= 16000 * dt / 1000;
    if (g.speed > maxs) { g.speed -= 9000 * dt / 1000; if (g.speed < maxs) g.speed = maxs; }
    if (g.state == ST_GOAL) g.speed -= 5000 * dt / 1000;
    if (g.speed < 0) g.speed = 0;

    if (g.speed > 0) {
        int32_t bite = g.speed < 1500 ? g.speed * 360 / 1500 : 360 + (g.speed - 1500) / 48;     /* x units a second */
        g.x += g.wheel * bite / 256 * dt / 1000;
        g.x -= curve_at(seg) * (g.speed / 100) / 4 * dt / 1000;                               /* bends push outward */
    }
    {
        int32_t lo = c[0], hi = c[0];
        for (k = 1; k < nc; k++) { if (c[k] < lo) lo = c[k]; if (c[k] > hi) hi = c[k]; }
        if (g.x < lo - 560) g.x = lo - 560;
        if (g.x > hi + 560) g.x = hi + 560;
    }
    g.bg += curve_at(seg) * (g.speed / 64) * dt / 1000;
    before = g.z;
    g.z += g.speed * dt / 1000;
    seg = g.z / SEG_LEN;

    if (!g.route && seg >= STAGE) {                       /* the fork: the side the car is on decides */
        g.route = g.x < 0 ? TH_PINES : TH_CANYON;
        g.x -= g.route == TH_PINES ? -SEP : SEP;
        say_game(STAGE_NAME[g.route], 2200);
    }
    if (g.state == ST_DRIVE) {
        g.drive_ms += dt;
        g.score += (g.z / 100 - before / 100);
        g.time_ms -= dt;
        if ((uint32_t)seg >= g.next_check) {
            if (g.next_check >= GOAL) {
                g.state = ST_GOAL;
                g.score += g.time_ms / 10;
                g.ev |= EV_GOAL;
                say_game("GOAL!", 1 << 30);
            } else {
                g.time_ms += BONUS_MS;
                g.ev |= EV_CHECK;
                if (g.next_check != STAGE) say_game("TIME BONUS", 1600);
                g.next_check += CHECK;
            }
        } else if (g.time_ms <= 0) {
            g.time_ms = 0;
            g.state = ST_OVER;
            g.ev |= EV_OVER;
            say_game("TIME UP", 1 << 30);
        }
    }

    for (i = 0; i < NCARS; i++) {                         /* the traffic */
        car_t *o = &g.car[i];
        int32_t was = o->z - before, rel, dx;
        o->z += o->speed * dt / 1000;
        rel = o->z - g.z;
        if (rel < -SEG_LEN * 3) car_place(o, g.z + SEG_LEN * (DRAW_SEGS + (int32_t)(g_rand() % 60u)));
        else if (rel > SEG_LEN * (DRAW_SEGS + 120)) car_place(o, g.z + SEG_LEN * DRAW_SEGS);
        if (in_fork_zone(o->z / SEG_LEN)) continue;       /* no traffic at the fork */
        if (was >= 300 && rel < 0 && g.state == ST_DRIVE) { g.score += 50; g.ev |= EV_PASS; }
        dx = o->x - g.x;
        if (was > 0 && rel < 280 && rel > -100 && dx < 125 && dx > -125 && g.speed > o->speed && g.crash_ms <= 0) {
            g.speed = o->speed / 2;
            g.x += dx > 0 ? -70 : 70;
            o->z = g.z + 340;
            g.ev |= EV_BUMP;
            say_game("BUMP!", 600);
        }
    }

    if (g.off && g.speed > 1500 && g.crash_ms <= 0) {     /* a tree, a rock, a post */
        for (i = before / SEG_LEN + 1; i <= seg; i++) {
            int32_t side, ox;
            for (side = -1; side <= 1; side += 2)
                if (scenery_at(i + 1, side, &ox) >= 0 && g.x - ox < 90 && ox - g.x < 90) {
                    g.speed = 0;
                    g.x -= side * 150;
                    crash(1200);
                    return;
                }
        }
    }
}

/* ---- drawing */
static int32_t r_px[DRAW_SEGS + 1], r_py[DRAW_SEGS + 1], r_pw[DRAW_SEGS + 1], r_clip[DRAW_SEGS];

static inline void hline(uint16_t *fb, int32_t y, int32_t x0, int32_t x1, uint16_t c)
{
    uint16_t sc = swap16(c), *row;
    if ((uint32_t)y >= RH) return;
    if (x0 < 0) x0 = 0;
    if (x1 > RW) x1 = RW;
    row = fb + y * RW;
    for (; x0 < x1; x0++) row[x0] = sc;
}
static void box(uint16_t *fb, int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c, int32_t clip)
{
    int32_t j;
    for (j = y < 0 ? 0 : y; j < y + h && j < clip; j++) hline(fb, j, x, x + w, c);
}

/* sprite id, w pixels wide, standing on (cx, by), cut off at row clip; body: three colours or 0 */
static void sprite(uint16_t *fb, uint32_t id, int32_t cx, int32_t by, int32_t w, int32_t clip, const uint16_t *body)
{
    const art_t *a = &ART[id];
    int32_t h, x0, y0, x, y, xa, xb, ya, yb;
    uint32_t sx_step, sy_step;
    if (w < 2 || w > 480) return;
    h = w * a->h / a->w;
    if (h < 1) return;
    x0 = cx - w / 2;
    y0 = by - h;
    sx_step = ((uint32_t)a->w << 16) / (uint32_t)w;
    sy_step = ((uint32_t)a->h << 16) / (uint32_t)h;
    xa = x0 < 0 ? -x0 : 0;
    xb = x0 + w > RW ? RW - x0 : w;
    ya = y0 < 0 ? -y0 : 0;
    if (clip > RH) clip = RH;
    yb = y0 + h > clip ? clip - y0 : h;
    for (y = ya; y < yb; y++) {
        const uint8_t *src = a->px + (((uint32_t)y * sy_step) >> 16) * a->w;
        uint16_t *dst = fb + (y0 + y) * RW + x0;
        for (x = xa; x < xb; x++) {
            uint32_t p = src[((uint32_t)x * sx_step) >> 16];
            if (p) dst[x] = swap16(body && p >= ART_BODY && p < ART_BODY + 3u ? body[p - ART_BODY] : ART_PAL[p]);
        }
    }
}

static uint16_t mix565(uint16_t a, uint16_t b, int32_t t)   /* t 0..256: a -> b */
{
    int32_t r = a >> 11, gg = (a >> 5) & 63, bb = a & 31;
    r += (((b >> 11) - r) * t) >> 8;
    gg += ((((b >> 5) & 63) - gg) * t) >> 8;
    bb += (((b & 31) - bb) * t) >> 8;
    return (uint16_t)(r << 11 | gg << 5 | bb);
}

typedef struct { uint16_t sky0, sky1, far, ground0, ground1, road0, road1, rumble0, rumble1; } theme_t;
static const theme_t THEMES[NTHEMES] = {
    {RGB(60, 30, 100), RGB(255, 150, 70), RGB(110, 50, 100), RGB(224, 182, 112), RGB(208, 164, 98),
     RGB(104, 96, 108), RGB(96, 88, 100), RGB(245, 240, 230), RGB(230, 80, 60)},
    {RGB(40, 110, 210), RGB(190, 225, 245), RGB(46, 84, 96), RGB(58, 142, 60), RGB(46, 122, 50),
     RGB(108, 108, 114), RGB(98, 98, 104), RGB(240, 240, 240), RGB(40, 40, 46)},
    {RGB(90, 40, 80), RGB(250, 190, 110), RGB(142, 62, 56), RGB(190, 104, 60), RGB(172, 90, 52),
     RGB(100, 88, 86), RGB(92, 80, 78), RGB(250, 220, 150), RGB(120, 60, 50)},
};
static const uint16_t CAR_COLS[5][3] = {
    {RGB(228, 60, 130), RGB(150, 30, 90), RGB(255, 150, 190)}, {RGB(240, 196, 40), RGB(170, 126, 20), RGB(255, 236, 140)},
    {RGB(96, 80, 210), RGB(60, 48, 140), RGB(170, 160, 250)}, {RGB(228, 228, 224), RGB(150, 150, 156), RGB(255, 255, 255)},
    {RGB(70, 170, 70), RGB(40, 110, 44), RGB(150, 230, 140)}};

static void gantry(uint16_t *fb, int32_t cx, int32_t y, int32_t w, int32_t clip, int goal)
{
    int32_t post = w / 12 + 1, h = w * 3 / 4 + 4, bar = w / 5 + 2, x0 = cx - w * 5 / 4, x1 = cx + w * 5 / 4, k;
    box(fb, x0 - post, y - h, post, h, RGB(200, 200, 210), clip);
    box(fb, x1, y - h, post, h, RGB(200, 200, 210), clip);
    for (k = 0; k < 16; k++) {
        int32_t a = x0 + (x1 - x0) * k / 16, b = x0 + (x1 - x0) * (k + 1) / 16;
        box(fb, a, y - h, b - a, bar / 2 + 1, k & 1 ? RGB(20, 20, 24) : goal ? RGB(255, 255, 255) : RGB(255, 186, 40), clip);
        box(fb, a, y - h + bar / 2, b - a, bar / 2 + 1, k & 1 ? goal ? RGB(255, 255, 255) : RGB(255, 186, 40) : RGB(20, 20, 24), clip);
    }
}

static void game_render(uint16_t *fb)
{
    int32_t seg = g.z / SEG_LEN, zfrac = g.z % SEG_LEN, i, y, maxy = RH, x = 0, dx, camx = g.x * ROADW / 256;
    int32_t camy = CAM_H + hill_at(seg) + (hill_at(seg + 1) - hill_at(seg)) * zfrac / SEG_LEN;
    uint32_t th = theme_at(seg), th0 = th;
    int32_t fade = 256;
    theme_t sky;
    if (seg >= STAGE && seg < STAGE + 128) { th0 = TH_COAST; fade = (seg - STAGE) * 2; }
    sky.sky0 = mix565(THEMES[th0].sky0, THEMES[th].sky0, fade);
    sky.sky1 = mix565(THEMES[th0].sky1, THEMES[th].sky1, fade);
    sky.far = mix565(THEMES[th0].far, THEMES[th].far, fade);
    sky.ground1 = mix565(THEMES[th0].ground1, THEMES[th].ground1, fade);
    for (y = 0; y <= HORIZON + 4; y++) hline(fb, y, 0, RW, mix565(sky.sky0, sky.sky1, y * 256 / (HORIZON + 4)));
    if (th == TH_COAST || fade < 256) {                  /* the sun going down, cut by bands of cloud */
        int32_t sx = 170 - (g.bg >> 9), r = 24, sy = HORIZON - 10 + (fade < 256 ? fade / 8 : 0);
        for (y = -r; y <= r; y++) {
            int32_t half = 0;
            while (half * half + y * y <= r * r) half++;
            if (sy + y <= HORIZON + 4 && !(y > -6 && (y & 7) < (y + 30) / 14))
                hline(fb, sy + y, sx - half, sx + half, mix565(RGB(255, 240, 120), RGB(255, 80, 90), (y + r) * 256 / (2 * r)));
        }
    }
    for (i = 0; i < RW; i++) {                           /* the far hills, scrolling with the bends */
        int32_t m = tr_sky[th][(uint32_t)((g.bg >> 8) + i / 2) & 255u] * fade / 256, top = HORIZON + 4 - m;
        for (y = top; y <= HORIZON + 4; y++)
            if ((uint32_t)y < RH) fb[y * RW + i] = swap16(sky.far);
    }
    for (y = HORIZON + 5; y < RH; y++) hline(fb, y, 0, RW, sky.ground1);

    dx = -(curve_at(seg) * zfrac) / SEG_LEN;
    for (i = 0; i <= DRAW_SEGS; i++) {
        int32_t zc = i * SEG_LEN - zfrac + 120;
        if (zc < 60) zc = 60;
        r_px[i] = RW / 2 + ((x - camx) * PROJ) / zc;
        r_py[i] = HORIZON + ((camy - hill_at(seg + i)) * PROJ) / zc;
        r_pw[i] = (ROADW * PROJ) / zc;
        x += dx;
        dx += curve_at(seg + i);
    }
    for (i = 0; i < DRAW_SEGS; i++) {                    /* the road, near to far, with a line the hills hide behind */
        int32_t s = seg + i, y0 = r_py[i], y1 = r_py[i + 1], yy, c[2], nc, k;
        int32_t light = (s / 3) & 1, line = s % CHECK < 2 && s >= CHECK;
        const theme_t *t = &THEMES[theme_at(s)];
        r_clip[i] = maxy;
        if (y1 >= maxy || y1 >= y0) continue;
        nc = (int32_t)roads_at(s, c);
        for (yy = y1 < 0 ? 0 : y1; yy < y0 && yy < maxy; yy++) {
            int32_t u = (yy - y1) * 256 / (y0 - y1);     /* 0 far .. 256 near */
            int32_t cx = r_px[i + 1] + (((r_px[i] - r_px[i + 1]) * u) >> 8);
            int32_t w = r_pw[i + 1] + (((r_pw[i] - r_pw[i + 1]) * u) >> 8), r = w / 7 + 1;
            hline(fb, yy, 0, RW, light ? t->ground0 : t->ground1);
            if (theme_at(s) == TH_COAST) {               /* the sea */
                int32_t far = c[0];
                if (nc > 1 && c[1] > far) far = c[1];
                int32_t shore = cx + far * w / 256 + w * 2;
                hline(fb, yy, shore, shore + w / 5 + 1, RGB(250, 236, 214));
                hline(fb, yy, shore + w / 5 + 1, RW, ((yy + (s >> 1)) & 5) ? RGB(60, 70, 140) : RGB(240, 130, 110));
            }
            for (k = 0; k < nc; k++)
                hline(fb, yy, cx + c[k] * w / 256 - w - r, cx + c[k] * w / 256 + w + r, light ? t->rumble0 : t->rumble1);
            for (k = 0; k < nc; k++)
                hline(fb, yy, cx + c[k] * w / 256 - w, cx + c[k] * w / 256 + w, line ? RGB(245, 245, 245) : light ? t->road0 : t->road1);
            if (light && !line)
                for (k = 0; k < nc; k++) {
                    int32_t m = cx + c[k] * w / 256, lw = w / 32 + 1;
                    hline(fb, yy, m - w / 3 - lw / 2, m - w / 3 + lw, RGB(240, 240, 240));
                    hline(fb, yy, m + w / 3 - lw / 2, m + w / 3 + lw, RGB(240, 240, 240));
                }
        }
        maxy = y1 < 0 ? 0 : y1;
    }
    for (i = DRAW_SEGS - 1; i > 0; i--) {                /* what stands on it, far to near */
        static const uint16_t SIZE[ART_NPAL] = {[SPR_PALM] = 160, [SPR_PINE] = 140, [SPR_CACTUS] = 90, [SPR_ROCK] = 180,
            [SPR_PILLAR] = 170, [SPR_BUSH] = 110, [SPR_LAMP] = 70, [SPR_ARROWS] = 230, [SPR_SEDAN] = 142,
            [SPR_VAN] = 134, [SPR_TRUCK] = 168};         /* widths, 1/256 of the half road */
        int32_t s = seg + i, w = r_pw[i], clip = r_clip[i], side, ox, k, id;
        if (s % CHECK == 0 && s > 0 && s <= GOAL) gantry(fb, r_px[i], r_py[i], w, clip, s == GOAL);
        for (side = -1; side <= 1; side += 2)
            if ((id = scenery_at(s, side, &ox)) >= 0)
                sprite(fb, (uint32_t)id, r_px[i] + ox * w / 256, r_py[i], w * SIZE[id] / 256, clip, 0);
        if (in_fork_zone(s)) continue;
        for (k = 0; k < NCARS; k++)
            if (g.car[k].z / SEG_LEN == s)
                sprite(fb, g.car[k].kind, r_px[i] + g.car[k].x * w / 256, r_py[i], w * SIZE[g.car[k].kind] / 256, clip,
                       CAR_COLS[g.car[k].col]);
    }
    {                                                    /* our car */
        int32_t cx = RW / 2, by = RH - 3;
        uint32_t id = g.wheel < -80 ? SPR_PLAYER_L : g.wheel > 80 ? SPR_PLAYER_R : SPR_PLAYER;
        if (g.crash_ms > 0) { id = (g.crash_ms / 90) & 1 ? SPR_PLAYER_L : SPR_PLAYER_R; by -= (g.crash_ms / 90) % 3 * 3; }
        else if (g.off && g.speed > 1500) { cx += (g.z / 90) % 3 - 1; by += (g.z / 130) % 2 * 2; }
        sprite(fb, id, cx, by, ART[id].w, RH, 0);
        if ((g.off && g.speed > 1500) || g.crash_ms > 600)
            for (i = 0; i < 14; i++) {                   /* dust */
                uint32_t h = g_hash((uint32_t)(g.z / 60 + i));
                box(fb, cx + ((i & 1) ? 26 : -34) + (int32_t)(h % 12u), RH - 12 + (int32_t)((h >> 5) % 8u), 3, 2,
                    THEMES[th].rumble0, RH);
            }
    }
}
