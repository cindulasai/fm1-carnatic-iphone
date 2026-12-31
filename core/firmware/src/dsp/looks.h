/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by voices.c. The presets past the first (docs/LEAD_TONES.md): each instrument's own model with its knobs moved, then a
 * stage that gives it one plain character: its body and its top, one resonance, how a note begins and dies, a tremolo, a
 * rounding, a second player. The first preset has none of it: not one sample goes through here. Each is far enough from every
 * other of its instrument to be told apart at once, by measure (tests/host/looks_test.c). */
typedef struct {
    int8_t base, k[4];                     /* the model's own style, 0..4; its four knobs' places, % */
    int8_t lo, hi;                         /* dB below 250 Hz, above 2.5 kHz */
    uint8_t f, q; int8_t g;                /* the resonance: Hz / 20, Q x 10, dB */
    uint8_t rate, depth;                   /* the tremolo: Hz x 10, % */
    uint8_t drive, two;                    /* %: the rounding; the second player (200: none, the sound itself wavers) */
    uint8_t rise, fall;                    /* ms: a note's beginning; 10 ms: to its -20 dB. 0: the instrument's own */
    int8_t level;                          /* dB x 5: as loud as the first */
} look_t;
#define OLD78 -20,-18, 60,12,9, 0,0, 55,200, 0,0      /* a 78: its narrow horn, and the disc's slow waver */
#define DUET 2,5, 0,0,0, 0,0, 0,100, 0,0
static const look_t LOOK[VX_NLEAD][VX_LOOKS - 1] = {
#include "looks_table.h"
};
typedef struct {
    const look_t *l;
    float a, b, lo, hi, g, turn, ph, depth, drive, two, up, e, env, fall, out, tap, peakat;
    int w, n;
    bq_t peak;
} dress_t;
static dress_t dress[2];                   /* the lead's; the violin's beside it */
#define TWO_LEN 1024
static int16_t two_mem[2][TWO_LEN] VX_POOL;

/* the preset's knobs into t; the model's style. The first: t as it is */
static int look_wear(int who, int voice, int ch, const float t[4], float own[4])
{
    dress_t *d = &dress[who];
    const look_t *l = ch > 0 && ch < VX_LOOKS ? &LOOK[voice][ch - 1] : 0;
    int i;
    for (i = 0; i < 4; i++)
        own[i] = l ? knob_span(0.01f * (float)l->k[i], t[i], 1, -1, 1) : t[i];
    if (l == d->l)
        return l ? l->base : 0;
    if (!d->l || !l) {
        d->a = d->b = d->peak.z1 = d->peak.z2 = 0.0f, d->e = d->env = 1.0f, d->n = 0;
    }
    d->l = l;
    if (!l) return 0;
    d->lo = fm_db2lin(l->lo) - 1.0f, d->hi = fm_db2lin(l->hi) - 1.0f;
    d->g = l->f ? fm_db2lin(l->g) - 1.0f : 0.0f;
    if (l->f) bq_bandpass(&d->peak, 20.0f * (float)l->f, 0.1f * (float)l->q);
    d->turn = 0.1f * (float)l->rate / VX_SR, d->depth = 0.01f * (float)l->depth;
    d->drive = 0.01f * (float)l->drive, d->two = 0.01f * (float)l->two;
    d->up = l->rise ? 2200.0f / ((float)l->rise * VX_SR) : 0.03f;
    d->fall = l->fall ? fm_expf(-230.3f / ((float)l->fall * VX_SR)) : 1.0f;
    d->out = fm_db2lin(0.2f * (float)l->level);
    return l->base;
}
static void look_strike(int who)           /* a note begins */
{
    dress_t *d = &dress[who];
    if (!d->l) return;
    d->e = 1.0f;
    if (d->l->rise) d->env *= 0.25f;
}
/* a block at a time, stage by stage: a third of the time of all of it on each sample */
static void look_sound(int who, float *y, int n)
{
    dress_t *d = &dress[who];
    int i;
    {
        const float lo = d->lo, hi = d->hi, g = d->g;
        float a = d->a, b = d->b;
        bq_t peak = d->peak;
        for (i = 0; i < n; i++) {
            const float x = y[i];
            a += 0.035f * (x - a);         /* 250 Hz */
            b += 0.30f * (x - b);          /* 2.5 kHz */
            y[i] = x + lo * a + hi * (x - b);
            if (g != 0.0f) y[i] += g * bq_tick(&peak, x);
        }
        d->a = fm_flush(a), d->b = fm_flush(b), d->peak = peak;
    }
    if (d->drive > 0.0f) {                 /* (as much of it for a soft note as for a loud one) */
        const float drive = d->drive;
        float top = d->peakat, inv = 0;
        for (i = 0; i < n; i++) {
            const float x = y[i];
            top = fm_maxf(fm_fabsf(x), top * 0.9997f);
            if (!(i & 15)) inv = 2.2f / (top + 1e-4f);
            const float z = fm_clampf(inv * x, -1.0f, 1.0f);
            y[i] = x + drive * (0.62f * top * z * (1.5f - 0.5f * z * z) - x);
        }
        d->peakat = fm_flush(top);
    }
    if (d->two > 0.0f) {                   /* the second player: a little late, a few cents off, never the same twice */
        const int waver = d->two > 1.0f;
        int16_t *m = two_mem[who];
        d->ph += (float)n * (waver ? 1.3f : 0.35f) / VX_SR;
        if (d->ph >= 1) d->ph -= 1;
        const float to = waver ? 130.0f + 30.0f * fm_sin_turns(d->ph)       /* 9 cents */
                               : 900.0f + 90.0f * fm_sin_turns(d->ph);      /* 20 ms late, 8 cents at most: more is noise */
        if (d->tap < 60) d->tap = to;
        const float by = 0.5f * (fm_clampf(to, 60, 1000) - d->tap) / (float)n, two = d->two;
        float tap = d->tap;
        int w = d->w;
        const int slow = d->n >= TWO_LEN;
        for (i = 0; i < n; i++) {
            m[w = (w + 1) & (TWO_LEN - 1)] = (int16_t)(16000.0f * fm_clampf(y[i], -2, 2));
            if (!slow) continue;
            tap += by;
            const int k = (int)tap;
            const float p = (float)m[(w - k) & (TWO_LEN - 1)], r = (float)m[(w - k - 1) & (TWO_LEN - 1)];
            const float late = (p + (tap - (float)k) * (r - p)) * (1.0f / 16000.0f);
            y[i] = waver ? late : 0.72f * (y[i] + two * late);
        }
        d->tap = tap, d->w = w;
        if (d->n < TWO_LEN) d->n += n;
    }
    {
        float e = d->e, env = d->env, ph = d->ph, out = d->out, half = 0;
        const float up = d->up, fall = d->fall;
        if (d->depth > 0.0f) {             /* the tremolo: a straight line across the block */
            const float at = 1.0f - d->depth * (0.5f + 0.5f * fm_sin_turns(ph));
            ph += d->turn * (float)n;
            if (ph >= 1) ph -= 1;
            half = 1.0f - d->depth * (0.5f + 0.5f * fm_sin_turns(ph));
            half = d->out * (half - at) / (float)n, out *= at, d->ph = ph;
        }
        for (i = 0; i < n; i++) {
            e *= fall;
            env += up * (e - env);
            y[i] *= env * (out += half);
        }
        d->e = fm_flush(e), d->env = fm_flush(env);
    }
}
/* a swara joined to the last with no new stroke: where the preset lets each die away, it is plucked again */
void vx_lead_joined(void) { if (dress[0].l && dress[0].l->fall) look_strike(0); }
