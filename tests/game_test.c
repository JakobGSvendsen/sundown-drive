/* SPDX-License-Identifier: GPL-3.0-only */
/* The game without the FM-1: a driver that steers, shifts and dodges must reach the goal by both ways; one that does
 * nothing must run out of time. Also draws a few moments to build/host (PPM). */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
static inline uint16_t swap16(uint32_t c) { return (uint16_t)(((c >> 8) & 0xFFu) | ((c & 0xFFu) << 8)); }
#define FM1_POOL
#include "game.h"

static int fails;
#define CHECK_(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static uint16_t fbuf[RW * RH];

static void shot(const char *name)
{
    char p[256];
    FILE *f;
    uint32_t i;
    snprintf(p, sizeof p, "build/host/game-%s.ppm", name);
    game_render(fbuf);
    if (!(f = fopen(p, "wb"))) return;
    fprintf(f, "P6 %d %d 255\n", RW, RH);
    for (i = 0; i < RW * RH; i++) {
        uint16_t c = swap16(fbuf[i]);
        fputc((c >> 11) * 255 / 31, f);
        fputc((c >> 5 & 63) * 255 / 63, f);
        fputc((c & 31) * 255 / 31, f);
    }
    fclose(f);
}

/* side: which way at the fork; skill 1: dodges traffic */
static void drive(int side, int skill, const char *tag)
{
    int frames = 0, crashes = 0, bumps = 0, next = 0, min_time = 1 << 30;
    static const int32_t AT[] = {300, 1000, 1200 - 30, 2130, 2330, 2440, 3100, 4000, 4780};
    game_reset();
    while (g.state != ST_GOAL && g.state != ST_OVER && frames < 20000) {
        int32_t seg = g.z / SEG_LEN, want = 0, c[2], i;
        uint32_t nc = roads_at(seg + 15, c);
        want = nc > 1 && !g.route ? side * SEP : 0;
        if (skill && !in_fork_zone(seg + 20)) {
            static const int32_t LANE[3] = {-165, 0, 165};
            int32_t k, bestk = 1, bests = -1000000;
            for (k = 0; k < 3; k++) {
                int32_t space = 100000;
                for (i = 0; i < NCARS; i++) {
                    int32_t rel = g.car[i].z - g.z;
                    if (rel > -200 && rel < space && abs(g.car[i].x - LANE[k]) < 100) space = rel;
                }
                if (space > 8000) space = 8000;
                space -= abs(g.x - LANE[k]) * 4;
                if (space > bests) { bests = space; bestk = k; }
            }
            want = LANE[bestk];
        }
        {
            int32_t steer = (want - g.x) * 4 + curve_at(seg) * 40;
            if (g.state == ST_DRIVE) g.gear = g.speed > 7800;
            game_step(33, steer, 1, 0);
        }
        crashes += !!(g.ev & EV_CRASH);
        bumps += !!(g.ev & EV_BUMP);
        g.ev = 0;
        if (g.state == ST_DRIVE && g.time_ms < min_time) min_time = g.time_ms;
        CHECK_(g.speed >= 0 && g.speed <= HI_MAX, "speed %d", g.speed);
        if (next < 9 && g.z / SEG_LEN >= AT[next]) {
            char n[32];
            snprintf(n, sizeof n, "%s-%d", tag, AT[next]);
            shot(n);
            next++;
        }
        frames++;
    }
    printf("%-8s state %d route %d  %.1f s  time left %.1f (lowest %.1f)  score %d  bumps %d crashes %d\n", tag, g.state,
           g.route, g.drive_ms / 1000.0, g.time_ms / 1000.0, min_time / 1000.0, g.score, bumps, crashes);
}

int main(void)
{
    int32_t i;
    game_build();
    for (i = 0; i < NTHEMES; i++)
        CHECK_(tr_hill[i][0] == 0 && tr_hill[i][STAGE - 1] == 0 && tr_curve[i][STAGE - 1] == 0, "stage %d does not end level", i);
    drive(-1, 1, "pines");
    CHECK_(g.state == ST_GOAL && g.route == TH_PINES, "no goal by the pines");
    drive(1, 1, "canyon");
    CHECK_(g.state == ST_GOAL && g.route == TH_CANYON, "no goal by the canyon");
    game_reset();
    for (i = 0; i < 3000; i++) game_step(33, 0, 0, 0);
    CHECK_(g.state == ST_OVER && g.z == 0, "standing still must time out");
    game_reset();                               /* full lock all the way: crashes, never a goal */
    for (i = 0; i < 6000; i++) { game_step(33, 256, 1, 0); }
    CHECK_(g.state == ST_OVER, "full lock reached the goal");
    printf(fails ? "game: %d FAILED\n" : "game: ok\n", fails);
    return fails != 0;
}
