/* SPDX-License-Identifier: GPL-3.0-only */
/* SUNDOWN DRIVE: an arcade road game for the M-VAVE FM-1 (game.h), with its own three driving songs.
 *
 *   OCT- OCT+  (or the keys F3 G3)   steer          KNOB 1       steer, as a wheel
 *   PLAY       (or the key G5)       gas            REC (or F5)  brake
 *   SEQ        (or the key E5)       low / high gear
 *   SELECT, PRESETS                  the song       KNOB 2       music volume      KNOB 3   engine volume
 *   ALGORITHM                        screen speed 12 / 20 MHz (back to 12 if the picture breaks up)
 *   HOME                             the start screen
 *
 * Integers only (no FPU on the chip). tests/host.c runs this file on a computer. */
#define APP_NAME "SUNDOWN DRIVE"
#ifndef DINGHY_DUAL_CORE
#define DINGHY_DUAL_CORE 0
#endif
#ifndef CHIP_RULES
#include "platform.c"                            /* (tools/chip_rules.sh brings the fake FM-1 itself) */
#endif
#include "mod_player.h"
#include "songs.h"
#include "game.h"
#include "sound.h"

#define VIEW_Y 40
#define KEY_LEFT 0
#define KEY_RIGHT 2
#define KEY_GEAR 23
#define KEY_BRAKE 24
#define KEY_GAS 26

/* ---- text helpers (no libc on the chip) */
static uint32_t t_len(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }
static void t_cpy(char *d, const char *s) { while ((*d++ = *s++) != 0) {} }
static void t_cat(char *d, const char *s) { t_cpy(d + t_len(d), s); }
static void u2s(char *b, uint32_t v)
{
    char t[11];
    uint32_t n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 10u);
    while (n) *b++ = t[--n];
    *b = 0;
}

/* ---- the sound */
static volatile uint8_t audio_hold;          /* the main loop is swapping the song: render nothing */
static void app_audio(int32_t *out, uint32_t n)
{
    if (audio_hold) return;
    mp_render(out, n);
    snd_block(out, n);
}

/* ---- state */
enum { PG_TITLE, PG_RACE };
static uint16_t view[2][RW * RH] FM1_POOL;
static uint8_t view_buf, page, fast_screen, led_cache[41];
static mp_song_t songs[2];
static uint8_t song_slot;
static int32_t track = -1, wheel_keys, wheel_knob, best;
static uint32_t last_frame, last_hud, save_at;

typedef struct { uint8_t magic, ver, track, music, engine, pad[3]; int32_t best; } saved_t;
#define SAVE_MAGIC 0x5Du
#define SAVE_VER 2u

static void changed(void) { save_at = fm1_ms + 4000u; if (!save_at) save_at = 1; }

static void tune_to(int32_t t)
{
    mp_song_t *s = &songs[song_slot ^ 1u];
    t = (t + (int32_t)NSTATIONS) % (int32_t)NSTATIONS;
    if (t == track || mp_load(s, STATIONS[t].data, STATIONS[t].size)) return;
    audio_hold = 1;
    mp_start(s, 0);
    song_slot ^= 1u;
    track = t;
    audio_hold = 0;
    changed();
}

static void screen_speed(uint32_t fast)
{
    fast_screen = (uint8_t)fast;
#if !defined(DINGHY_HOST) && !defined(DINGHY_WEB) && !defined(CHIP_RULES)
    lcd_sync();
    fm1_lcd_baud(fast ? 2u : LCD_BAUD);
#endif
}

/* ---- drawing */
static void centre(int32_t y, const char *s, uint16_t c) { cv_text(120 - text_w(&FONT_S, s) / 2, y, &FONT_S, s, c); }

static void draw_top(void)
{
    char b[32];
    cv_begin(240, VIEW_Y, C_BLACK);
    if (page == PG_TITLE) {
        cv_text(120 - text_w(&FONT_L, "SUNDOWN DRIVE") / 2, 3, &FONT_L, "SUNDOWN DRIVE", C_HI);
    } else {
        int32_t t = (g.time_ms + 999) / 1000;
        cv_text(4, 3, &FONT_S, "TIME", C_GRAY);
        u2s(b, (uint32_t)t);
        cv_text(42, 2, &FONT_L, b, t <= 10 ? RGB(255, 60, 40) : C_HI);
        u2s(b, (uint32_t)(g.speed * 19 / 1000));
        t_cat(b, " KM/H");
        cv_text(236 - text_w(&FONT_S, b), 3, &FONT_S, b, C_HI);
        t_cpy(b, "SCORE ");
        u2s(b + 6, (uint32_t)g.score);
        cv_text(236 - text_w(&FONT_S, b), 21, &FONT_S, b, C_AMB);
        cv_text(104, 3, &FONT_S, g.gear ? "HIGH" : "LOW", C_WHITE);
    }
    cv_blit(0, 0);
}

static void draw_bottom(void)
{
    char b[40];
    cv_begin(240, 240 - VIEW_Y - RH, C_BLACK);
    if (page == PG_TITLE) {
        t_cpy(b, "< ");
        t_cat(b, STATIONS[track].name);
        t_cat(b, " >");
        centre(2, b, C_HI);
        if (best) { t_cpy(b, "PLAY: GO   BEST "); u2s(b + t_len(b), (uint32_t)best); }
        else t_cpy(b, "PLAY: GO   SELECT: SONG");
        centre(21, b, C_GRAY);
    } else {
        if (g.state == ST_READY) { u2s(b, (uint32_t)((g.ready_ms + 999) / 1000)); centre(2, b, C_WHITE); }
        else if (g.msg && g.msg_ms > 0) centre(2, g.msg, C_WHITE);
        else centre(2, STAGE_NAME[theme_at(g.z / SEG_LEN)], C_AMB);
        if (g.state == ST_GOAL || g.state == ST_OVER) centre(21, "PLAY: AGAIN   HOME: MENU", C_GRAY);
        else {                                       /* how far to the goal, and the fork on the way */
            int32_t p = g.z / SEG_LEN * 200 / GOAL;
            cv_rect(20, 28, 200, 3, C_DIM);
            cv_rect(20, 28, p > 200 ? 200 : p, 3, C_HI);
            cv_rect(119, 24, 2, 11, C_AMB);
            cv_rect(219, 24, 2, 11, C_WHITE);
        }
    }
    cv_blit(0, VIEW_Y + RH);
}

static void draw_view(void)
{
    view_buf ^= 1u;
    game_render(view[view_buf]);
    lcd_blit(0, VIEW_Y, RW, RH, view[view_buf]);
}

static void go_page(uint32_t p)
{
    page = (uint8_t)p;
    game_reset();
    wheel_keys = wheel_knob = 0;
    last_frame = 0;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_view();
    draw_top();
    draw_bottom();
}

/* ---- settings */
static void settings_store(void)
{
    saved_t s;
    memset(&s, 0, sizeof s);
    s.magic = SAVE_MAGIC;
    s.ver = SAVE_VER;
    s.track = (uint8_t)track;
    s.music = snd.music;
    s.engine = snd.engine;
    s.best = best;
    audio_hold = 1;
    settings_save(&s, sizeof s);
    audio_hold = 0;
}

static void volume(volatile uint8_t *v, int32_t d)
{
    int32_t n = *v + (d > 0 ? 1 : -1);
    if (n >= 0 && n <= 10) { *v = (uint8_t)n; changed(); }
}

/* ---- controls */
static void buttons_in(void)
{
    uint32_t rel, pr = fm1_input_edges(&rel), keys = fm1_input_note_edges();
    int32_t d;
    if (pr & (1u << BTN_HOME)) go_page(PG_TITLE);
    if ((d = fm1_enc_take(ENC_SELECT)) != 0) { tune_to(track + (d > 0 ? 1 : -1)); draw_bottom(); }
    if ((d = fm1_enc_take(ENC_PRESETS)) != 0) { tune_to(track + (d > 0 ? 1 : -1)); draw_bottom(); }
    if (page == PG_TITLE) {
        if ((pr & (1u << BTN_PLAY)) || (keys >> KEY_GAS & 1u)) go_page(PG_RACE);
    } else {
        if ((pr & (1u << BTN_SEQ)) || (keys >> KEY_GEAR & 1u)) { g.gear ^= 1u; draw_top(); }
        if ((g.state == ST_GOAL || g.state == ST_OVER) && g.speed < 2000 && (pr & (1u << BTN_PLAY))) go_page(PG_RACE);
    }
    if ((d = fm1_enc_take(ENC_KNOB1)) != 0) {
        wheel_knob += (d > 0 ? 1 : -1) * 90;
        if (wheel_knob > 256) wheel_knob = 256;
        if (wheel_knob < -256) wheel_knob = -256;
    }
    if ((d = fm1_enc_take(ENC_KNOB2)) != 0) volume(&snd.music, d);
    if ((d = fm1_enc_take(ENC_KNOB3)) != 0) volume(&snd.engine, d);
    if ((d = fm1_enc_take(ENC_ALGORITHM)) != 0) screen_speed(d > 0);
    (void)fm1_enc_take(ENC_KNOB4);
}

static void beep(uint32_t hz, uint32_t ms) { snd.beep_ms = (uint16_t)ms; snd.beep_hz = (uint16_t)hz; }

static void game_events(void)
{
    uint32_t e = g.ev;
    g.ev = 0;
    if (e & EV_COUNT) beep(440, 120);
    if (e & EV_GO) beep(880, 300);
    if (e & EV_BUMP) snd.hit = 1;
    if (e & EV_CRASH) snd.hit = 2;
    if (e & EV_CHECK) beep(1320, 260);
    if (e & EV_GOAL) beep(1760, 700);
    if (e & EV_OVER) beep(220, 700);
    if ((e & (EV_GOAL | EV_OVER)) && g.score > best) { best = g.score; changed(); }
}

static void race_frame(uint32_t dt)
{
    uint32_t held = fm1_in.buttons, keys = fm1_in.notes;
    int32_t dir = (int32_t)((held >> BTN_OCT_UP | keys >> KEY_RIGHT) & 1u) - (int32_t)((held >> BTN_OCT_DOWN | keys >> KEY_LEFT) & 1u);
    int gas = (int)((held >> BTN_PLAY | keys >> KEY_GAS) & 1u), brake = (int)((held >> BTN_REC | keys >> KEY_BRAKE) & 1u);
    int32_t ramp = (int32_t)dt * 2, steer, rpm = 0;
    if (dir) { wheel_keys += dir * ramp; if (wheel_keys * dir < 0) wheel_keys = 0; wheel_knob = 0; }
    else wheel_keys = 0;
    if (wheel_keys > 256) wheel_keys = 256;
    if (wheel_keys < -256) wheel_keys = -256;
    if (wheel_knob > 0) { wheel_knob -= (int32_t)dt / 8; if (wheel_knob < 0) wheel_knob = 0; }
    if (wheel_knob < 0) { wheel_knob += (int32_t)dt / 8; if (wheel_knob > 0) wheel_knob = 0; }
    steer = dir ? wheel_keys : wheel_knob;
    game_step((int32_t)dt, steer, gas, brake);
    game_events();
    if (g.state != ST_OVER || g.speed) {             /* four ratios to hear, whatever the lever says */
        int32_t band = g.gear ? HI_MAX / 3 + 200 : LO_MAX / 2 + 200;
        rpm = 55 + (g.speed % band) * 110 / band + g.speed / 260;
        if (g.state == ST_READY) rpm = gas ? 150 : 55;
    }
    snd.rpm_hz = (uint16_t)rpm;
    snd.load = (uint8_t)gas;
    snd.rough = (uint8_t)(g.off && g.speed > 1500);
}

static void led(uint32_t id, int on)
{
    if (id > 40u || led_cache[id] == (uint8_t)(on ? 2 : 1)) return;
    led_cache[id] = (uint8_t)(on ? 2 : 1);
    fm1_led_key(id, on);
}

static void leds_update(void)
{
    int race = page == PG_RACE;
    led(BTN_PLAY, race ? 1 : (fm1_ms / 400u) & 1u);
    led(BTN_SEQ, race && g.gear);
    led(KEY_LED(KEY_LEFT), race);
    led(KEY_LED(KEY_RIGHT), race);
    led(KEY_LED(KEY_GAS), race);
    led(KEY_LED(KEY_BRAKE), race);
    led(KEY_LED(KEY_GEAR), race && g.gear);
}

/* ---- the platform's two calls */
static void app_init(void)
{
    saved_t s;
    int32_t t = 0;
    palette_set(1);
    mp_req.width_q8 = 100;
    mp_req.interp = 1;                       /* smooth, not the Amiga's grit: these are synth pads */
    if (settings_load(&s, sizeof s) == 0 && s.magic == SAVE_MAGIC && s.ver == SAVE_VER) {
        t = s.track < NSTATIONS ? s.track : 0;
        snd.music = s.music <= 10u ? s.music : 8u;
        snd.engine = s.engine <= 10u ? s.engine : 5u;
        best = s.best > 0 ? s.best : 0;
    }
    game_build();
    tune_to(t);
    save_at = 0;
    go_page(PG_TITLE);
}

static void app_loop(void)
{
    uint32_t now = fm1_ms;
    if (platform_screen_take()) { draw_view(); draw_top(); draw_bottom(); }
    buttons_in();
    if (mp.ended) {
        audio_hold = 1;
        mp.ended = 0;
        mp.order = 0; mp.row = 0; mp.tick = 0; mp.tick_left = 0;
        audio_hold = 0;
    }
    if (save_at && (int32_t)(now - save_at) >= 0 && (page == PG_TITLE || g.state != ST_DRIVE)) {   /* a flash erase stalls: never mid-race */
        save_at = 0;
        settings_store();
    }
    if (page == PG_RACE && now - last_frame >= 33u) {
        uint32_t dt = last_frame ? now - last_frame : 0u;
        last_frame = now;
        race_frame(dt);
        draw_view();
        if (now - last_hud >= 200u) { last_hud = now; draw_top(); draw_bottom(); }
    } else if (page == PG_TITLE) {
        snd.rpm_hz = 0;
        snd.rough = 0;
    }
    leds_update();
}
