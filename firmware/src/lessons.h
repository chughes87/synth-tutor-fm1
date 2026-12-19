/* SPDX-License-Identifier: GPL-3.0-only */
/* lessons.h: DIAL-IN's course. Each challenge: the controls you may turn (on KNOB 1..4), where they start, the
 * sound to match, how close counts (on sy_dist's 0..127 scale), and whether the screen shows your values.
 * Copyright (C) 2026 chughes87. Original lesson content. */
#ifndef LESSONS_H
#define LESSONS_H
#include "synth.h"

#define NO_P 255u
typedef struct {
    uint8_t chapter;                            /* index into CHAPTER */
    const char *title;                          /* FONT_L: A-Z, 0-9, space; 11 characters at most */
    const char *tip;                            /* one line of FONT_S, 29 characters at most */
    uint8_t live[4];                            /* SY_ parameters on KNOB 1..4 (NO_P: none) */
    uint8_t tol;                                /* how close counts */
    uint8_t show;                               /* 1: your values on the screen as bars; 0: by ear only */
    sy_patch_t start, target;
} lesson_t;

static const char *const CHAPTER[] = {"BASICS", "CUTOFF", "RESONANCE", "ENVELOPE"};
#define NCHAPTER (sizeof CHAPTER / sizeof CHAPTER[0])

/*                                              WAVE        CUT  RES  ATT  DEC  SUS  REL  VOL */
static const lesson_t LESSONS[] = {
    {0, "LOUDER", "MATCH HOW LOUD IT IS", {SY_VOLUME, NO_P, NO_P, NO_P}, 12, 1,
        {{SY_SAW_W,    100,  10,   0,  60, 127,  25,  45}}, {{SY_SAW_W,    100,  10,   0,  60, 127,  25, 110}}},
    {0, "SHAPES", "SINE IS PURE, SAW IS BUZZY", {SY_WAVE, NO_P, NO_P, NO_P}, 0, 1,
        {{SY_SINE_W,   127,   0,   0,  60, 127,  25, 100}}, {{SY_SAW_W,    127,   0,   0,  60, 127,  25, 100}}},
    {0, "HOLLOW", "SQUARE IS HOLLOW, LIKE A REED", {SY_WAVE, NO_P, NO_P, NO_P}, 0, 1,
        {{SY_SAW_W,    127,   0,   0,  60, 127,  25, 100}}, {{SY_SQUARE_W, 127,   0,   0,  60, 127,  25, 100}}},
    {0, "BY EAR", "NOW WITHOUT THE NAMES", {SY_WAVE, SY_VOLUME, NO_P, NO_P}, 12, 0,
        {{SY_SQUARE_W, 127,   0,   0,  60, 127,  25,  60}}, {{SY_TRI_W,    127,   0,   0,  60, 127,  25, 100}}},

    {1, "DARKER", "LOWER CUTOFF, FEWER HIGHS", {SY_CUTOFF, NO_P, NO_P, NO_P}, 10, 1,
        {{SY_SAW_W,    115,  10,   0,  60, 127,  25, 100}}, {{SY_SAW_W,     55,  10,   0,  60, 127,  25, 100}}},
    {1, "BRIGHTER", "OPEN IT UP AGAIN", {SY_CUTOFF, NO_P, NO_P, NO_P}, 10, 1,
        {{SY_SAW_W,     35,  10,   0,  60, 127,  25, 100}}, {{SY_SAW_W,     92,  10,   0,  60, 127,  25, 100}}},
    {1, "MUFFLED", "THE SAME, BY EAR", {SY_CUTOFF, NO_P, NO_P, NO_P}, 8, 0,
        {{SY_SAW_W,    110,  10,   0,  60, 127,  25, 100}}, {{SY_SAW_W,     68,  10,   0,  60, 127,  25, 100}}},
    {1, "TONE", "SHAPE FIRST, THEN BRIGHTNESS", {SY_WAVE, SY_CUTOFF, NO_P, NO_P}, 8, 0,
        {{SY_SAW_W,    110,  10,   0,  60, 127,  25, 100}}, {{SY_SQUARE_W,  45,  10,   0,  60, 127,  25, 100}}},

    {2, "A PEAK", "RESONANCE BOOSTS THE CUTOFF", {SY_RESO, NO_P, NO_P, NO_P}, 12, 1,
        {{SY_SAW_W,     60,   0,   0,  60, 127,  25, 100}}, {{SY_SAW_W,     60,  90,   0,  60, 127,  25, 100}}},
    {2, "RING", "FIND THE PEAK, THEN HOW HIGH", {SY_CUTOFF, SY_RESO, NO_P, NO_P}, 10, 1,
        {{SY_SAW_W,     90,  20,   0,  60, 127,  25, 100}}, {{SY_SAW_W,     45, 100,   0,  60, 127,  25, 100}}},
    {2, "A HINT", "A LITTLE GOES A LONG WAY", {SY_RESO, NO_P, NO_P, NO_P}, 10, 0,
        {{SY_SAW_W,     70, 110,   0,  60, 127,  25, 100}}, {{SY_SAW_W,     70,  50,   0,  60, 127,  25, 100}}},
    {2, "SQUELCH", "ALL THREE, BY EAR", {SY_WAVE, SY_CUTOFF, SY_RESO, NO_P}, 8, 0,
        {{SY_SAW_W,    100,  10,   0,  60, 127,  25, 100}}, {{SY_SQUARE_W,  38, 110,   0,  60, 127,  25, 100}}},

    {3, "SWELL", "ATTACK: HOW SLOWLY IT STARTS", {SY_ATTACK, NO_P, NO_P, NO_P}, 12, 1,
        {{SY_SAW_W,     80,  20,   0,  60, 127,  25, 100}}, {{SY_SAW_W,     80,  20,  88,  60, 127,  25, 100}}},
    {3, "TAIL", "RELEASE: HOW LONG IT FADES", {SY_RELEASE, NO_P, NO_P, NO_P}, 12, 1,
        {{SY_SAW_W,     80,  20,   0,  60, 127,  10, 100}}, {{SY_SAW_W,     80,  20,   0,  60, 127,  92, 100}}},
    {3, "PLUCK", "NO SUSTAIN: DECAY SETS LENGTH", {SY_DECAY, SY_SUSTAIN, NO_P, NO_P}, 12, 1,
        {{SY_SAW_W,     80,  20,   0,  60, 127,  25, 100}}, {{SY_SAW_W,     80,  20,   0,  58,   0,  25, 100}}},
    {3, "PAD", "ALL FOUR, BY EAR", {SY_ATTACK, SY_DECAY, SY_SUSTAIN, SY_RELEASE}, 12, 0,
        {{SY_SAW_W,     60,  20,   0,  20,  20,  10, 100}}, {{SY_SAW_W,     60,  20,  80,  70,  90,  95, 100}}},
};
#define NLESSON (sizeof LESSONS / sizeof LESSONS[0])
#endif
