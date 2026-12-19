/* SPDX-License-Identifier: GPL-3.0-only */
/* synth.h: DIAL-IN's teaching synth, a classic one-oscillator subtractive voice, in integers only (no FPU on the
 * chip, no 64-bit division).
 *
 *   oscillator  SINE, TRIANGLE, SAW, SQUARE (saw and square band-limited with polyBLEP)
 *   filter      a resonant low-pass (Chamberlin state variable, run twice a sample so it reaches 12 kHz)
 *   amp env     attack, decay, sustain, release (attack linear, decay and release exponential)
 *
 * A patch is a row of bytes, 0..127 each (SY_WAVE 0..3), so the tutor can compare two of them. The voice plays one
 * patch at a time: the tutor points it at the target or at the player's own (sy_t.patch). Mono, last note wins.
 * Copyright (C) 2026 chughes87. */
#ifndef SYNTH_H
#define SYNTH_H
#include <stdint.h>

enum { SY_SINE_W, SY_TRI_W, SY_SAW_W, SY_SQUARE_W, SY_NWAVE };
enum { SY_WAVE, SY_CUTOFF, SY_RESO, SY_ATTACK, SY_DECAY, SY_SUSTAIN, SY_RELEASE, SY_VOLUME, SY_NP };
typedef struct { uint8_t p[SY_NP]; } sy_patch_t;

static const char *const SY_PNAME[SY_NP] = {"WAVE", "CUTOFF", "RESONANCE", "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "VOLUME"};
static const char *const SY_WNAME[SY_NWAVE] = {"SINE", "TRIANGLE", "SAW", "SQUARE"};
static const uint8_t SY_PMAX[SY_NP] = {SY_NWAVE - 1, 127, 127, 127, 127, 127, 127, 127};
static const sy_patch_t SY_INIT = {{SY_SAW_W, 90, 20, 0, 60, 127, 30, 100}};   /* a plain, open saw */

#define SY_HZ(hz) ((uint32_t)(hz) * 97392u)     /* Hz -> phase step at 44.1 kHz */
#define SY_SUB 32u                              /* control rate: every 32 frames (0.73 ms) */
#define SY_ONE (1 << 24)                        /* the envelope's full scale */

#include "sine.h"
#include "synth_tables.h"

typedef struct {
    const sy_patch_t *volatile patch;           /* what plays (main loop: one pointer store) */
    volatile uint32_t inc_tgt;                  /* the note's phase step (main loop) */
    volatile uint32_t gate;                     /* a key is down (main loop); */
    volatile uint32_t trig;                     /* ... and a new one came: the envelope starts again (the ISR clears it) */
    uint32_t ph, inc, sub;
    int32_t env;                                /* 0..SY_ONE */
    uint32_t stage;                             /* 0 idle, 1 attack, 2 decay / sustain, 3 release */
    int32_t low, band;                          /* the filter */
    int32_t f, q;                               /* its coefficients, Q15 (q = 1 / Q) */
    volatile int32_t amp;                       /* the envelope as the screen sees it, Q15 */
} sy_t;

static int32_t sy_sine(uint32_t ph)             /* -32767..32767 over 2^32, linear between table steps */
{
    uint32_t i = ph >> 22, fr = (ph >> 7) & 32767u;
    int32_t a = SY_SINE[i], b = SY_SINE[i + 1u];
    return a + (((b - a) * (int32_t)fr) >> 15);
}

static void sy_init(sy_t *s, const sy_patch_t *p)
{
    uint32_t i;
    uint8_t *b = (uint8_t *)s;
    for (i = 0; i < sizeof *s; i++) b[i] = 0;
    s->patch = p;
    s->inc = s->inc_tgt = SY_HZ(220);
    s->f = SY_FC[100];
    s->q = 46000;
}

/* polyBLEP: the correction, Q15 (+-32768 = +-1), for a step of -2 at phase 0 */
static int32_t sy_blep(uint32_t ph, uint32_t inc)
{
    uint32_t sh = inc > 0x00FFFFFFu ? 8u : 0u;  /* (keep t's division in 32 bits) */
    int32_t t;
    if (!inc) return 0;
    if (ph < inc) {                             /* just after the step: t = ph / inc, 0..1 */
        t = (int32_t)(((ph >> sh) << 15) / ((inc >> sh) ? (inc >> sh) : 1u));
        return t + t - ((t * t) >> 15) - 32768;
    }
    if (ph > 0u - inc) {                        /* just before it: t = (ph - 2^32) / inc, -1..0 */
        t = -(int32_t)((((0u - ph) >> sh) << 15) / ((inc >> sh) ? (inc >> sh) : 1u));
        return ((t * t) >> 15) + t + t + 32768;
    }
    return 0;
}

static int32_t sy_osc(uint32_t wave, uint32_t ph, uint32_t inc)
{
    int32_t v;
    switch (wave) {
    case SY_SINE_W: return sy_sine(ph);
    case SY_TRI_W:
        v = (int32_t)(ph >> 15);                /* 0..131071 */
        v = v < 65536 ? v - 32768 : 98303 - v;
        return v;
    case SY_SAW_W:
        return (int32_t)(ph >> 16) - 32768 - sy_blep(ph, inc);
    default:
        v = ph < 0x80000000u ? 32767 : -32767;
        return v + sy_blep(ph, inc) - sy_blep(ph + 0x80000000u, inc);
    }
}

static void sy_control(sy_t *s, const sy_patch_t *p)   /* every SY_SUB frames: the envelope and the filter */
{
    int32_t sus = (int32_t)p->p[SY_SUSTAIN] * (SY_ONE / 127);
    if (s->trig) { s->trig = 0; if (!s->stage) s->inc = s->inc_tgt; s->stage = 1; }   /* (from silence: no glide in) */
    if (!s->gate && s->stage && s->stage < 3u) s->stage = 3;
    switch (s->stage) {
    case 1:
        s->env += (int32_t)SY_ATT[p->p[SY_ATTACK] & 127u];
        if (s->env >= SY_ONE) { s->env = SY_ONE; s->stage = 2; }
        break;
    case 2:
        s->env = sus + (int32_t)(((int64_t)(s->env - sus) * SY_DEC[p->p[SY_DECAY] & 127u]) >> 16);
        break;
    case 3:
        s->env = (int32_t)(((int64_t)s->env * SY_DEC[p->p[SY_RELEASE] & 127u]) >> 16);
        if (s->env < 256) { s->env = 0; s->stage = 0; }
        break;
    default: s->env = 0;
    }
    s->f = SY_FC[p->p[SY_CUTOFF] & 127u];
    s->q = 46340 - (int32_t)p->p[SY_RESO] * 350;   /* 1.414 (no peak) .. 0.06 (a near whistle), Q15 */
    s->amp = s->env >> 9;
}

/* adds n stereo frames to out; vol Q15 */
static void sy_render(sy_t *s, int32_t *out, uint32_t n, int32_t vol)
{
    const sy_patch_t *p = s->patch;
    uint32_t i, wave;
    int32_t gain;
    if (!p) return;                             /* (the audio starts before app_main has set up the voice) */
    wave = p->p[SY_WAVE] % SY_NWAVE;
    gain = vol * (int32_t)p->p[SY_VOLUME] * (int32_t)p->p[SY_VOLUME] / (127 * 127);   /* (fits 32 bits) */
    for (i = 0; i < n; i++) {
        int32_t x, high, y, e, k;
        if (!s->sub) {
            s->sub = SY_SUB;
            s->inc += (int32_t)(s->inc_tgt - s->inc) / 8;   /* (a click-free change of note) */
            sy_control(s, p);
        }
        s->sub--;
        if (!s->stage) { s->low = s->band = 0; continue; }
        s->ph += s->inc;
        x = sy_osc(wave, s->ph, s->inc) * 3 >> 3;   /* headroom for the resonance */
        for (k = 0; k < 2; k++) {               /* Chamberlin SVF, twice */
            s->low += (int32_t)(((int64_t)s->f * s->band) >> 15);
            high = x - s->low - (int32_t)(((int64_t)s->q * s->band) >> 15);
            s->band += (int32_t)(((int64_t)s->f * high) >> 15);
            if (s->band > 400000) s->band = 400000; else if (s->band < -400000) s->band = -400000;
            if (s->low > 400000) s->low = 400000; else if (s->low < -400000) s->low = -400000;
        }
        e = s->env >> 9;                        /* Q15 */
        y = (int32_t)(((int64_t)s->low * e) >> 15);
        y = (int32_t)(((int64_t)y * gain) >> 15);
        y = y > 32000 ? 32000 : y < -32000 ? -32000 : y;
        out[2u * i] += y;
        out[2u * i + 1u] += y;
    }
}

/* how far apart two patches are on one control, 0 = the same; the tutor's tolerance is on this scale (0..127) */
static uint32_t sy_dist(const sy_patch_t *a, const sy_patch_t *b, uint32_t k)
{
    int32_t d = (int32_t)a->p[k] - (int32_t)b->p[k];
    if (k == SY_WAVE) return d ? 127u : 0u;
    return (uint32_t)(d < 0 ? -d : d);
}
#endif
