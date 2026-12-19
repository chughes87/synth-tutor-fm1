/* SPDX-License-Identifier: GPL-3.0-only */
/* DIAL-IN: learn sound design by ear on the M-VAVE FM-1. Built on Dinghy (zvenson), on Felucca's platform, by way of
 * Khoomei. The synth is in synth.h, the course in lessons.h.
 *
 * A challenge plays a TARGET sound; you turn the knobs until YOURS sounds the same, then check it.
 *
 *   keys       play the side that is lit: TARGET or YOURS
 *   KNOB 1..4  the challenge's controls (named on the screen); turning one switches to YOURS
 *   SELECT     pressed: TARGET / YOURS; turned: the previous / next challenge (up to the first one not passed)
 *   PRESETS    turned: the previous / next chapter
 *   PLAY       the demo: a short phrase on the TARGET, then on YOURS
 *   REC        check: every control within reach passes; a miss says which way to go. After a pass REC goes on
 *   ARP        FREE PLAY: the whole synth on the knobs (KNOB 1 WAVE, 2 CUTOFF, 3 RESONANCE); ENV there
 *              puts the envelope on them (ATTACK, DECAY, SUSTAIN, RELEASE); ARP again = back to the course
 *   OCT- OCT+  the octave
 *   GLO        the GLOBAL page: KNOB 1 MIDI channel, SELECT pressed = VIBE LINK OFF > ON > CONTROL (FM-1)
 *   MASTER     the volume (platform.c); MIDI CC 7 too
 *   MIDI in    notes from USB or the TRS jack, pitch bend, sustain, all notes off
 *
 * Rules of the road (the chip has no FPU and no libgcc): integers only, no float, no 64-bit division.
 * tests/host.c runs this file on a computer: the screen as a PNG, the sound as a WAV. */
#include <stdint.h>
#define APP_NAME "DIAL-IN"
static void app_idle(void);
static void clock_rt(uint32_t st);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI in (platform.c) */
#define MIDI_RT_HOOK(st) clock_rt(st)           /* clock and transport as they arrive: kit_clock.h */
#define LCD_MIRROR 1                            /* what is painted also goes to FM-1 Mirror: kit_mirror.h */
#include "platform.c"
#if BOARD_SMK37
#include "smk_wheel.h"
#endif

/* ---- the sound (runs in the audio ISR: keep it short, no flash, no screen) */
#include "synth.h"
#include "lessons.h"
static sy_t sy;                                 /* (patch 0 until app_main: sy_render stays silent) */
static sy_patch_t target, yours, freep;         /* the challenge's two sides; free play's own */
static volatile int32_t wheel_q12;              /* the SMK-37's pitch wheel, 1/4096 semitone */
static volatile uint32_t note_inc_now;          /* the note, unbent (main loop) */
#include "kit_clock.h"

static void play(uint32_t note, uint32_t vel);
static void stop(uint32_t note);
static void all_off(void);
#define MIDI_NOTE(on, note, vel) ((on) ? play(note, vel) : stop(note))
#define MIDI_PANIC() all_off()
#include "kit_midi.h"

static void app_audio(int32_t *out, uint32_t n)
{
    clock_audio(n);
    sy.inc_tgt = (uint32_t)(((uint64_t)note_inc_now * pitch_q16(bend_q12() + wheel_q12)) >> 16);
    sy_render(&sy, out, n, midi_vol_q15());
}

/* ---- notes (main loop): mono, the last key held wins */
static const uint32_t INC_C9[12] = {            /* MIDI 120..131 (C9..B9); lower octaves shift right */
    815363807u, 863847862u, 915214929u, 969636441u, 1027294024u, 1088380105u,
    1153098554u, 1221665363u, 1294309365u, 1371273005u, 1452813141u, 1539201906u};
static uint32_t note_inc(uint32_t note) { return INC_C9[note % 12u] >> (10u - note / 12u); }
static uint8_t held[16];
static uint32_t nheld, last_note = 255;
static uint32_t demo_t, demo_on;                /* PLAY's phrase: when it started; 1 while it runs */

static void voice_update(void)
{
    if (!nheld) { sy.gate = 0; return; }
    if (held[nheld - 1u] != last_note || !sy.gate) {
        last_note = held[nheld - 1u];
        note_inc_now = note_inc(last_note);
        sy.trig = 1;
    }
    sy.gate = 1;
}
static void play(uint32_t note, uint32_t vel)
{
    uint32_t i;
    (void)vel;
    if (note > 127u) return;
    demo_on = 0;                                /* a key stops the demo */
    for (i = 0; i < nheld; i++) if (held[i] == note) return;
    if (nheld == sizeof held) { for (i = 1; i < nheld; i++) held[i - 1u] = held[i]; nheld--; }
    held[nheld++] = (uint8_t)note;
    voice_update();
}
static void stop(uint32_t note)
{
    uint32_t i, j;
    for (i = j = 0; i < nheld; i++) if (held[i] != note) held[j++] = held[i];
    nheld = j;
    voice_update();
}
static void all_off(void) { nheld = 0; demo_on = 0; voice_update(); }
static int quiet(void) { return !sy.gate && !sy.stage; }

#include "kit_link.h"                           /* the FM-1 as the VIBE FM's controller */
#include "kit_mirror.h"                         /* FM-1 Mirror: the screen on a computer */
#define BACKUP_STOP() (all_off(), clock_stop())
#include "kit_backup.h"                         /* the backup page: settings to a file and back */

/* ---- what survives a power-off (DIAL-IN's own store: STORE_MAGIC "DIAL") */
#define SET_VER 1u
#define MAX_LESSON 64u
static struct {
    uint8_t oct, ch, ver, link, cur, pad1, pad2, pad3;
    uint8_t stars[MAX_LESSON];                  /* the best result of each challenge: 0 not passed, 1..3 */
    sy_patch_t freep;                           /* free play's patch */
} set, SET_DEFAULT = {0, 0, SET_VER, 0, 0, 0, 0, 0, {0}, {{SY_SAW_W, 90, 20, 0, 60, 127, 30, 100}}};

static void set_check(void)
{
    uint32_t i;
    if ((int8_t)set.oct < -2 || (int8_t)set.oct > 2) set.oct = 0;
    if (set.ch > 16u) set.ch = 0;
    if (set.link > 1u) set.link = 0;
    if (set.cur >= NLESSON) set.cur = 0;
    for (i = 0; i < MAX_LESSON; i++) if (set.stars[i] > 3u) set.stars[i] = 0;
    for (i = 0; i < SY_NP; i++) if (set.freep.p[i] > SY_PMAX[i]) set.freep.p[i] = SY_PMAX[i];
    set.freep.p[SY_VOLUME] = 100;               /* (no knob turns it: MASTER is the volume) */
}
static void set_load(void)
{
    if (settings_load(&set, sizeof set) || set.ver != SET_VER) set = SET_DEFAULT;
    set_check();
}

/* ---- the course */
static uint32_t side;                           /* 0 YOURS, 1 TARGET */
static uint32_t tries;                          /* checks on this challenge so far */
static uint32_t verdict;                        /* 0 not checked since the last turn, 1 missed, 2 passed */
static uint8_t miss[4];                         /* per knob: 0 fine, 1 too low, 2 too high (after a check) */
static uint32_t mode;                           /* 0 the course, 1 free play (knobs: tone), 2 free play (envelope) */

static uint32_t unlocked(void)                  /* the furthest challenge you may open: the first not passed */
{
    uint32_t i;
    for (i = 0; i < NLESSON; i++) if (!set.stars[i]) return i;
    return NLESSON - 1u;
}
static void lesson_open(uint32_t i)
{
    const lesson_t *l = &LESSONS[i];
    set.cur = (uint8_t)i;
    target = l->target;
    yours = l->start;
    side = 0; tries = 0; verdict = 0;
    miss[0] = miss[1] = miss[2] = miss[3] = 0;
}
static void sound_side(void)                    /* which patch the voice plays */
{
    sy.patch = mode ? &freep : side ? &target : &yours;
}
static uint32_t check(void)                     /* REC: 1 if every live control is within reach */
{
    const lesson_t *l = &LESSONS[set.cur];
    uint32_t k, ok = 1;
    for (k = 0; k < 4u; k++) {
        uint32_t p = l->live[k];
        miss[k] = 0;
        if (p == NO_P) continue;
        if (sy_dist(&yours, &target, p) > l->tol) {
            ok = 0;
            miss[k] = yours.p[p] < target.p[p] ? 1u : 2u;
        }
    }
    tries++;
    if (ok) {
        uint32_t st = tries == 1u ? 3u : tries == 2u ? 2u : 1u;
        if (st > set.stars[set.cur]) set.stars[set.cur] = (uint8_t)st;
    }
    return ok;
}
/* a miss, in words: which way to go (index: parameter, then 1 too low / 2 too high) */
static const char *const HINT[SY_NP][2] = {
    {"LISTEN TO THE SHAPE", "LISTEN TO THE SHAPE"},
    {"TOO DARK", "TOO BRIGHT"},
    {"NEEDS MORE RING", "TOO MUCH RING"},
    {"STARTS TOO FAST", "STARTS TOO SLOWLY"},
    {"FALLS TOO FAST", "FALLS TOO SLOWLY"},
    {"HOLDS TOO QUIET", "HOLDS TOO LOUD"},
    {"STOPS TOO SOON", "RINGS TOO LONG"},
    {"TOO QUIET", "TOO LOUD"},
};

/* PLAY: the phrase on the TARGET, then on YOURS: a long note, two short ones, a pause, the same again */
#define DEMO_SIDE_MS 1800u
static void demo_poll(void)
{
    static const uint16_t ON[3] = {0, 900, 1150}, OFF[3] = {700, 1050, 1300};
    static const uint8_t NOTE[3] = {48, 55, 60};
    uint32_t t, half, k, g = 0, nt = 255;
    if (!demo_on) return;
    t = fm1_ms - demo_t;
    if (t >= 2u * DEMO_SIDE_MS) { demo_on = 0; sy.gate = 0; return; }
    half = t >= DEMO_SIDE_MS;
    side = half ? 0u : 1u;
    sound_side();
    t -= half * DEMO_SIDE_MS;
    for (k = 0; k < 3u; k++) if (t >= ON[k] && t < OFF[k]) { g = 1; nt = NOTE[k] + 12u * (uint32_t)((int8_t)set.oct); }
    if (g && (nt != last_note || !sy.gate)) { last_note = nt; note_inc_now = note_inc(nt); sy.trig = 1; }
    sy.gate = g;
}

/* ---- the screen */
#define C_ACC RGB(64, 200, 190)                 /* teal */
#define C_TGT RGB(240, 150, 60)                 /* the TARGET: orange */
#define C_TXT RGB(200, 200, 200)
#define C_OFF RGB(90, 90, 90)
#define C_OK RGB(90, 210, 110)
#define C_BAD RGB(230, 90, 80)

static char *put(char *p, const char *a) { while (*a) *p++ = *a++; *p = 0; return p; }
static char *put_u(char *p, uint32_t v)
{
    char b[10];
    uint32_t n = 0;
    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *p++ = b[--n];
    *p = 0;
    return p;
}

static void draw_head(void)                     /* the name over a strip of waveforms */
{
    static const char SUB[] = "LEARN SYNTHS BY EAR  v" APP_VER;
    int32_t x, y, py = 30;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    cv_begin(240, 60, RGB(12, 24, 30));
    for (x = 0; x < 240; x++) {                 /* sine, triangle, saw, square, a quarter of the strip each */
        uint32_t ph = (uint32_t)(x % 60) * 71582788u, w = (uint32_t)x / 60u;
        int32_t v = sy_osc(w, ph, 0) * 9 / 32767;
        y = 30 - v;
        if (x) cv_line(x - 1, py, x, y, RGB(40, 120, 124));
        py = y;
    }
    cv_text((240 - text_w(&FONT_L, APP_NAME)) / 2, 2, &FONT_L, APP_NAME, C_ACC);
    cv_text((240 - text_w(&FONT_S, SUB)) / 2, 40, &FONT_S, SUB, RGB(180, 210, 210));
    cv_blit(0, 0);
    lcd_fill(0, 61, 240, 2, C_ACC);
}

static char *draw_stars(char *p, uint32_t n)   /* "* * *" for 1..3 stars, nothing for 0 */
{
    uint32_t i;
    for (i = 0; i < n && i < 3u; i++) { if (i) *p++ = ' '; *p++ = '*'; }
    *p = 0;
    return p;
}

static void draw_lesson(void)                   /* the chapter, the title, the tip */
{
    const lesson_t *l = &LESSONS[set.cur];
    char s[40], *p;
    p = put(s, CHAPTER[l->chapter % NCHAPTER]);
    p = put(p, "  ");
    p = put_u(p, set.cur + 1u); p = put(p, "/"); p = put_u(p, NLESSON);
    p = put(p, "  ");
    draw_stars(p, set.stars[set.cur]);
    draw_text_box(0, 66, 240, &FONT_S, s, C_ACC, 1);
    draw_text_box(0, 84, 240, &FONT_L, l->title, C_WHITE, 1);
    if (verdict == 1u) draw_text_box(0, 118, 240, &FONT_S, "YOURS > TARGET", C_TGT, 1);
    else draw_text_box(0, 118, 240, &FONT_S, l->tip, C_TXT, 1);
}

static uint32_t free_param(uint32_t k);
static void draw_value_row(int32_t y, uint32_t k, uint32_t p, const sy_patch_t *pt, uint32_t show, uint32_t mk)
{
    char s[24], *q = put(s, "K");
    *q++ = (char)('1' + k); *q = 0;
    q = put(q, " ");
    put(q, SY_PNAME[p]);
    cv_text(8, y, &FONT_S, s, mk == 0u ? C_TXT : C_BAD);
    if (verdict == 1u && !mode) {               /* after a miss: yours, then the target (orange) */
        int32_t x;
        if (p == SY_WAVE) {
            x = cv_text(112, y, &FONT_S, SY_WNAME[yours.p[p] % SY_NWAVE], mk ? C_BAD : C_OK);
            x = cv_text(x + 4, y, &FONT_S, ">", C_OFF);
            cv_text(x + 4, y, &FONT_S, SY_WNAME[target.p[p] % SY_NWAVE], C_TGT);
        } else {
            char v[8];
            put_u(v, yours.p[p]);
            x = cv_text(136, y, &FONT_S, v, mk ? C_BAD : C_OK);
            x = cv_text(x + 8, y, &FONT_S, ">", C_OFF);
            put_u(v, target.p[p]);
            cv_text(x + 8, y, &FONT_S, v, C_TGT);
        }
        return;
    }
    if (!show) { cv_text(150, y, &FONT_S, "BY EAR", C_OFF); return; }
    if (p == SY_WAVE) { cv_text(120, y, &FONT_S, SY_WNAME[pt->p[p] % SY_NWAVE], C_ACC); return; }
    cv_rect(120, y + 4, 112, 8, RGB(40, 44, 48));
    cv_rect(120, y + 4, (int32_t)pt->p[p] * 112 / 127, 8, C_ACC);
}

static void draw_controls(void)                 /* the knobs of this challenge (or of free play): 4 rows of 18 px, drawn
                                                 * two at a time (the canvas holds 64 rows) */
{
    const lesson_t *l = &LESSONS[set.cur];
    uint32_t h, k;
    for (h = 0; h < 2u; h++) {
        cv_begin(240, 36, C_BLACK);
        for (k = 2u * h; k < 2u * h + 2u; k++) {
            int32_t y = (int32_t)(k - 2u * h) * 18;
            if (mode) { if (free_param(k) != NO_P) draw_value_row(y, k, free_param(k), &freep, 1, 0); }
            else if (l->live[k] != NO_P) draw_value_row(y, k, l->live[k], &yours, l->show, miss[k]);
        }
        cv_blit(0, 140u + 36u * h);
    }
}

static void draw_side(void)                     /* TARGET / YOURS, and the verdict or a hint */
{
    const lesson_t *l = &LESSONS[set.cur];
    char s[40];
    uint32_t k;
    if (mode) {
        draw_text_box(0, 220, 240, &FONT_S, mode == 1u ? "FREE PLAY: TONE   ENV = ENV" : "FREE PLAY: ENV   ENV = TONE", C_ACC, 1);
        return;
    }
    if (verdict == 2u) {
        char *p = put(s, "PASSED  ");
        p = draw_stars(p, tries == 1u ? 3u : tries == 2u ? 2u : 1u);
        put(p, set.cur + 1u < NLESSON ? "   REC = NEXT" : "   THE END!");
        draw_text_box(0, 220, 240, &FONT_S, s, C_OK, 1);
        return;
    }
    if (verdict == 1u && !side) {
        for (k = 0; k < 4u; k++)
            if (miss[k]) { draw_text_box(0, 220, 240, &FONT_S, HINT[l->live[k]][miss[k] - 1u], C_BAD, 1); return; }
    }
    draw_text_box(0, 220, 240, &FONT_S, side ? "> TARGET <   SEL = YOURS" : "> YOURS <   SEL = TARGET",
                  side ? C_TGT : C_ACC, 1);
}

static void draw_free(void)
{
    lcd_fill(0, 66, 240, 74, C_BLACK);
    draw_text_box(0, 84, 240, &FONT_L, "FREE PLAY", C_WHITE, 1);
    draw_text_box(0, 118, 240, &FONT_S, "ARP = BACK TO THE COURSE", C_TXT, 1);
}

static void draw_global(void)
{
    char s[40], *p;
    lcd_fill(0, 66, 240, 174, C_BLACK);
    draw_text_box(0, 84, 240, &FONT_S, "GLOBAL", C_ACC, 1);
    p = put(s, "K1 MIDI CH   ");
    if (set.ch) put_u(p, set.ch); else put(p, "OMNI");
    draw_text_box(0, 110, 240, &FONT_S, s, C_TXT, 1);
#if !BOARD_SMK37
    p = put(s, "SEL VIBE LINK  ");
    put(p, LINK_NAME[link_mode % 3u]);
    draw_text_box(0, 130, 240, &FONT_S, s, C_TXT, 1);
#endif
    draw_text_box(0, 196, 240, &FONT_S, "GLO = BACK", C_OFF, 1);
}

/* ---- MIDI in: from the main loop, and from app_idle while the screen draws (idle_ok) */
static uint32_t idle_ok;
static void app_idle(void)
{
    if (idle_ok) midi_poll(1);
}

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static void turn(sy_patch_t *pt, uint32_t p, int32_t e)   /* a knob's detents on one control */
{
    if (p == SY_WAVE) pt->p[p] = (uint8_t)clampi((int32_t)pt->p[p] + e, 0, SY_NWAVE - 1);
    else pt->p[p] = (uint8_t)clampi((int32_t)pt->p[p] + e * 2, 0, 127);
}
static uint32_t free_param(uint32_t k)          /* free play's knob k */
{
    static const uint8_t TONE[4] = {SY_WAVE, SY_CUTOFF, SY_RESO, NO_P}   /* (the volume is MASTER's) */;
    return mode == 2u ? SY_ATTACK + k : TONE[k];
}

static void app_main(void)
{
    uint32_t prev = 0, k, t_change = 0, dirty = 0, page = 0, redraw = ~0u;   /* page: 0 the course / free play, 1 GLOBAL */
    uint8_t keyheld[27] = {0};
    static const uint8_t ENCS[4] = {ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4};
#if BOARD_SMK37
    static const uint8_t WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
    uint8_t pad_note[16] = {0}, ext_note[FM1_NKEY] = {0};
    smk_pw_t wheel = {0};
    smk_pad_events = 1;
#endif
    set_load();
    freep = set.freep;
    lesson_open(set.cur);
    sy_init(&sy, &yours);
    midi_ch = set.ch;
    link_set(set.link);
    draw_head();
    for (;;) {
        uint32_t keys, down, up, rel, b, lit = 0, chg = 0;
        int32_t oct = (int8_t)set.oct, e;
        uint32_t base = (uint32_t)(53 + 12 * oct);   /* key 0 = F3 */
        if (mirror_poll()) { draw_head(); redraw = ~0u; }
        if (backup_poll()) { platform_poll(); continue; }
        platform_poll();
        clock_poll();
        if (link_mode == 2u) {                  /* VIBE LINK CONTROL: the panel is the VIBE's */
            int32_t o = oct;
            if (link_control(&o)) { draw_head(); redraw = ~0u; prev = fm1_in.notes; }
            if (o != oct) { set.oct = (uint8_t)o; dirty = 1; t_change = fm1_ms; }
            set.link = link_mode;
            midi_poll(0);
            all_off();
            continue;
        }
        keys = fm1_in.notes;
        down = keys & ~prev;
        up = prev & ~keys;
        prev = keys;
        for (k = 0; k < 27u; k++) {
#if BOARD_SMK37
            uint32_t vel = fm1_in.key_vel[SMK_KEY_F3 + k];
#else
            uint32_t vel = 100;
#endif
            if (down >> k & 1u) { keyheld[k] = (uint8_t)(base + k); key_note(1, keyheld[k], vel); }
            if (up >> k & 1u) key_note(0, keyheld[k], 0);
        }
#if BOARD_SMK37
        while ((e = smk_extkey_take()) >= 0) {
            uint32_t key = (uint32_t)e >> 8, vel = (uint32_t)e & 0x7Fu;
            if (key >= FM1_NKEY) continue;
            if (vel) { ext_note[key] = (uint8_t)(base + key - SMK_KEY_F3); key_note(1, ext_note[key], vel); }
            else if (ext_note[key]) { key_note(0, ext_note[key], 0); ext_note[key] = 0; }
        }
        while ((e = smk_pad_take()) >= 0) {
            uint32_t pad = ((uint32_t)e >> 8) & 15u, vel = (uint32_t)e & 0x7Fu;
            uint32_t w = pad < 8u ? pad + 8u : pad - 8u;
            if (vel) { pad_note[pad] = (uint8_t)(base + WHITE[w]); key_note(1, pad_note[pad], vel); }
            else if (pad_note[pad]) { key_note(0, pad_note[pad], 0); pad_note[pad] = 0; }
        }
        wheel_q12 = smk_pw_bend(&wheel, fm1_in.wheel[0], fm1_ms);
#endif
        b = fm1_input_edges(&rel);
        link_buttons(b, rel);
        link_master();
        if (b & (1u << BTN_OCT_DOWN) && oct > -2) { set.oct = (uint8_t)(oct - 1); dirty = 1; t_change = fm1_ms; }
        if (b & (1u << BTN_OCT_UP) && oct < 2) { set.oct = (uint8_t)(oct + 1); dirty = 1; t_change = fm1_ms; }
        if (b & (1u << BTN_GLO)) { page ^= 1u; redraw = ~0u; }
        if (b & (1u << BTN_HOME) && page) { page = 0; redraw = ~0u; }
        if (page == 1u) {                       /* GLOBAL */
            if ((e = link_enc_take(ENC_KNOB1)) != 0) { set.ch = (uint8_t)clampi((int32_t)set.ch + e, 0, 16); chg = 1; }
            if (b & (1u << BTN_SEL)) { link_set(link_mode + 1u); set.link = link_mode; chg = 1; }
            if (chg) { dirty = 1; t_change = fm1_ms; redraw = ~0u; }
            if (link_mode == 2u) { all_off(); continue; }
        } else {
            if (b & (1u << BTN_ARP)) {          /* FREE PLAY on / off */
                mode = mode ? 0u : 1u; demo_on = 0; redraw = ~0u;
            }
            if (mode) {                         /* FREE PLAY: the whole synth */
                if (b & (1u << BTN_ENV)) { mode = mode == 1u ? 2u : 1u; redraw = ~0u; }
                for (k = 0; k < 4u; k++)
                    if ((e = link_enc_take(ENCS[k])) != 0 && free_param(k) != NO_P) { turn(&freep, free_param(k), e); chg = 1; }
                if (chg) { set.freep = freep; dirty = 1; t_change = fm1_ms; redraw |= 2u; }
            } else {                            /* the course */
                const lesson_t *l = &LESSONS[set.cur];
                for (k = 0; k < 4u; k++)
                    if ((e = link_enc_take(ENCS[k])) != 0 && l->live[k] != NO_P) {
                        turn(&yours, l->live[k], e);
                        side = 0; demo_on = 0;
                        if (verdict) { verdict = 0; redraw = ~0u; } else redraw |= 6u;
                    }
                if (b & (1u << BTN_SEL)) { side ^= 1u; demo_on = 0; redraw |= 4u; }   /* (a miss's values stay up) */
                if (b & (1u << BTN_PLAY)) { demo_on = 1; demo_t = fm1_ms; nheld = 0; }
                if (b & (1u << BTN_REC)) {
                    if (verdict == 2u && set.cur + 1u < NLESSON) lesson_open(set.cur + 1u);
                    else if (verdict != 2u) verdict = check() ? 2u : 1u;
                    dirty = 1; t_change = fm1_ms; redraw = ~0u;
                }
                if ((e = link_enc_take(ENC_SELECT)) != 0) {   /* the previous / next challenge, as far as unlocked */
                    int32_t c = clampi((int32_t)set.cur + (e > 0 ? 1 : -1), 0, (int32_t)unlocked());
                    if ((uint32_t)c != set.cur) { lesson_open((uint32_t)c); dirty = 1; t_change = fm1_ms; redraw = ~0u; }
                }
                if ((e = link_enc_take(ENC_PRESETS)) != 0) {  /* the previous / next chapter's first challenge */
                    int32_t ch = (int32_t)l->chapter + (e > 0 ? 1 : -1);
                    uint32_t i;
                    for (i = 0; i < NLESSON; i++)
                        if ((int32_t)LESSONS[i].chapter == ch && i <= unlocked()) {
                            lesson_open(i); dirty = 1; t_change = fm1_ms; redraw = ~0u; break;
                        }
                }
            }
        }
        demo_poll();
        if (!demo_on) sound_side();
        midi_ch = set.ch;
        midi_poll(0);
        oct = (int8_t)set.oct;
        base = (uint32_t)(53 + 12 * oct);
        for (k = 0; k < nheld; k++)
            if (held[k] >= base && held[k] < base + 27u) lit |= 1u << (held[k] - base);
        for (k = 0; k < 27u; k++) fm1_led_key(KEY_LED(k), lit >> k & 1u);
        fm1_led_key(BTN_OCT_DOWN, oct < 0);
        fm1_led_key(BTN_OCT_UP, oct > 0);
        fm1_led_key(BTN_GLO, page == 1u);
        fm1_led_key(BTN_ARP, mode != 0u);
        fm1_led_key(BTN_ENV, mode == 2u);
        fm1_led_key(BTN_PLAY, demo_on);
        fm1_led_key(BTN_SEL, !mode && side);
        fm1_led_key(BTN_REC, !mode && verdict == 2u);
#if BOARD_SMK37
        for (k = 0; k < 16u; k++) {
            uint32_t w = k < 8u ? k + 8u : k - 8u, on = lit >> WHITE[w] & 1u;
            padled_set(k, on ? 30 : 2, on ? 110 : 6, on ? 100 : 6);
        }
        padled_flush();
#endif
        idle_ok = 1;
        {                                       /* the demo flips the sides: show it */
            static uint32_t side_drawn = ~0u;
            if (side != side_drawn) { side_drawn = side; redraw |= 4u; }
        }
        if (redraw) {
            uint32_t r = redraw;
            redraw = 0;
            if (page == 1u) { if (r == ~0u) draw_global(); }
            else {
                if (r == ~0u) { lcd_fill(0, 66, 240, 174, C_BLACK); if (mode) draw_free(); else draw_lesson(); }
                if (r & 2u) draw_controls();
                if (r & 4u) draw_side();
            }
        }
        idle_ok = 0;
        if (dirty && quiet() && fm1_ms - t_change > 2000u) {   /* 2 s after the change, and silent (an erase stalls the sound) */
            set_check();
            settings_save(&set, sizeof set);
            dirty = 0;
        }
    }
}
