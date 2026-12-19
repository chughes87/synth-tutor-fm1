/* SPDX-License-Identifier: GPL-3.0-only */
/* synth.h and lessons.h on the host: the filter darkens, resonance stays bounded at every cutoff, the envelope ends,
 * and every challenge starts wrong and is passed by its own target. */
#include <stdio.h>
#include <stdlib.h>
#include "synth.h"
#include "lessons.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static int32_t buf[2 * 44100];
/* n frames of note (inc) held `on` frames; returns the peak, and in *zc the brightness: how much the signal moves from
 * one sample to the next against how big it is (x1000) */
static int32_t render(const sy_patch_t *p, uint32_t inc, uint32_t n, uint32_t on, uint32_t *zc, int32_t *tail)
{
    sy_t s;
    uint32_t i;
    int32_t peak = 0, prev = 0;
    uint64_t dsum = 0, asum = 1;
    sy_init(&s, p);
    s.inc_tgt = inc; s.gate = 1; s.trig = 1;
    for (i = 0; i < n; i += 256u) {
        uint32_t m = n - i < 256u ? n - i : 256u, k;
        if (i >= on) s.gate = 0;
        for (k = 0; k < 2u * m; k++) buf[k] = 0;
        sy_render(&s, buf, m, 32767);
        for (k = 0; k < m; k++) {
            int32_t v = buf[2u * k];
            if (abs(v) > peak) peak = abs(v);
            dsum += (uint64_t)abs(v - prev); asum += (uint64_t)abs(v);
            prev = v;
        }
    }
    if (zc) *zc = (uint32_t)(dsum * 1000u / asum);
    if (tail) *tail = s.stage ? 1 : 0;
    return peak;
}

int main(void)
{
    sy_patch_t p = SY_INIT;
    uint32_t zc_hi, zc_lo, c, i, k;
    int32_t pk, tail;
    {                                           /* the audio runs before app_main sets up the voice: silent, no crash */
        static sy_t z;
        buf[0] = 0;
        sy_render(&z, buf, 64, 32767);
        CHECK(buf[0] == 0, "an unset voice should be silent");
    }
    /* the filter: a saw at 110 Hz, cutoff open vs low: fewer zero crossings (fewer highs) when low */
    p.p[SY_RESO] = 0;
    p.p[SY_CUTOFF] = 127; render(&p, SY_HZ(110), 22050, 22050, &zc_hi, 0);
    p.p[SY_CUTOFF] = 30;  render(&p, SY_HZ(110), 22050, 22050, &zc_lo, 0);
    CHECK(zc_lo < zc_hi, "cutoff 30 should be darker than 127 (brightness %u vs %u)", zc_lo, zc_hi);
    /* every wave and cutoff at full resonance: bounded, and sounding */
    for (k = 0; k < SY_NWAVE; k++)
        for (c = 0; c <= 127u; c += 9u) {
            p.p[SY_WAVE] = (uint8_t)k; p.p[SY_CUTOFF] = (uint8_t)c; p.p[SY_RESO] = 127;
            pk = render(&p, SY_HZ(220), 8000, 8000, 0, 0);
            CHECK(pk <= 32000, "wave %u cutoff %u reso 127: peak %d", k, c, pk);
            CHECK(c < 20u || pk > 300, "wave %u cutoff %u reso 127: silent (%d)", k, c, pk);
        }
    /* the release ends: 0.2 s held, a short release, silent well within a second */
    p = SY_INIT; p.p[SY_RELEASE] = 40;
    render(&p, SY_HZ(220), 44100, 8820, 0, &tail);
    CHECK(!tail, "the envelope should have ended");
    /* the course: each challenge starts wrong (some live control out of reach) and its target passes */
    for (i = 0; i < NLESSON; i++) {
        const lesson_t *l = &LESSONS[i];
        uint32_t off = 0, live = 0;
        for (k = 0; k < 4u; k++) {
            uint32_t q = l->live[k];
            if (q == NO_P) continue;
            live++;
            CHECK(q < SY_NP, "lesson %u: knob %u has no control", i + 1u, k + 1u);
            if (sy_dist(&l->start, &l->target, q) > l->tol) off++;
            CHECK(l->target.p[q] <= SY_PMAX[q] && l->start.p[q] <= SY_PMAX[q], "lesson %u: out of range", i + 1u);
        }
        CHECK(live > 0, "lesson %u: nothing to turn", i + 1u);
        CHECK(off > 0, "lesson %u: already passed at the start", i + 1u);
        for (k = 0; k < SY_NP; k++) {           /* what is not live must be the same on both sides */
            uint32_t j, isl = 0;
            for (j = 0; j < 4u; j++) isl |= l->live[j] == k;
            CHECK(isl || l->start.p[k] == l->target.p[k], "lesson %u: %s differs but is not on a knob", i + 1u, SY_PNAME[k]);
        }
        CHECK(l->chapter < NCHAPTER, "lesson %u: no chapter", i + 1u);
    }
    printf("synth and course: %s (%u challenges)\n", fails ? "FAILED" : "ok", (unsigned)NLESSON);
    return fails != 0;
}
