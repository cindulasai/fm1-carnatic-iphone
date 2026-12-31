/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1 Carnatic voices (voices.h). Float only; big buffers in the device's pool RAM. */
#include "voices.h"
#include "practice.h"
#include "fastmath.h"

#ifdef EN_HOST
#define VX_POOL
#else
#define VX_POOL __attribute__((section(".pool")))
#endif

static uint32_t rng = 0x9E3779B9u;
static float xrand(uint32_t *s)          /* -1 .. 1, from its own stream */
{
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return (float)(int32_t)*s * (1.0f / 2147483648.0f);
}
static float frand(void) { return xrand(&rng); }
static float lrand(uint32_t *s)          /* -1 .. 1, its own stream, one multiply (the breath, the rosin) */
{
    *s = *s * 1664525u + 1013904223u;
    return (float)(int32_t)*s * (1.0f / 2147483648.0f);
}

static int finite(float x) { return x == x && x < 1e30f && x > -1e30f; }

/* ------------------------------------------------------------------ strings ---
 * A Karplus-Strong string: a delay line, a one-pole loss filter, and a fractional read. The period is the delay plus
 * the filter's group delay at low frequencies, (1 - a) / a samples, so the pitch is exact within the interpolation.
 * Jawari: the string's speaking length shortens while it is displaced toward the bridge (jaw samples per unit), which
 * keeps folding energy into the upper partials as long as the string rings loud. */
#define KS_LEN 2048
typedef struct {
    float *buf;
    int w;
    float delay, a, lp, g, jaw, last, env;
} ks_t;

static float ks_tick(ks_t *s)
{
    float d = s->delay - s->jaw * s->last, rp, fr, y;
    int i0, i1;
    if (d < 2.0f)
        d = 2.0f;
    rp = (float)s->w - d;
    if (rp < 0.0f)
        rp += (float)KS_LEN;
    i0 = (int)rp;
    fr = rp - (float)i0;
    i1 = (i0 + 1) & (KS_LEN - 1);
    y = s->buf[i0] + fr * (s->buf[i1] - s->buf[i0]);
    s->lp += s->a * (y - s->lp);
    s->lp = fm_flush(s->lp);
    y = s->lp * s->g;
    s->buf[s->w] = y;
    s->w = (s->w + 1) & (KS_LEN - 1);
    s->last = y > 0.0f ? y : 0.0f;
    s->env += (fm_fabsf(y) - s->env) * 0.002f;
    return y;
}

/* The same n samples in one run, the string's state held in registers: the tanpura's four, a block at a time. */
static void ks_run(ks_t *s, float *out, int n)
{
    float *buf = s->buf, last = s->last, lp = s->lp, env = s->env;
    const float delay = s->delay, jaw = s->jaw, a = s->a, g = s->g;
    int w = s->w, i;
    for (i = 0; i < n; i++) {
        float d = delay - jaw * last, rp, fr, y;
        int i0, i1;
        if (d < 2.0f)
            d = 2.0f;
        rp = (float)w - d;
        if (rp < 0.0f)
            rp += (float)KS_LEN;
        i0 = (int)rp;
        fr = rp - (float)i0;
        i1 = (i0 + 1) & (KS_LEN - 1);
        y = buf[i0] + fr * (buf[i1] - buf[i0]);
        lp += a * (y - lp);
        lp = fm_flush(lp);
        y = lp * g;
        buf[w] = y;
        w = (w + 1) & (KS_LEN - 1);
        last = y > 0.0f ? y : 0.0f;
        env += (fm_fabsf(y) - env) * 0.002f;
        out[i] = y;
    }
    s->w = w, s->last = last, s->lp = lp, s->env = env;
}

/* tune: period in samples, brightness a (0..1, 1 = no loss filter), t60 seconds */
static void ks_tune(ks_t *s, float hz, float a, float t60)
{
    float period, gd;
    hz = fm_clampf(hz, 30.0f, 4000.0f);
    period = VX_SR / hz;
    gd = (1.0f - a) / a;
    s->delay = fm_clampf(period - gd, 2.0f, (float)(KS_LEN - 4));
    s->a = a;
    s->g = fm_powf(0.001f, 1.0f / (t60 * hz));   /* -60 dB after t60 seconds of round trips */
}

/* pluck: a soft displacement (a raised-cosine bump, its peak at `pos` of the length) plus a little noise, smoothed */
static void ks_pluck(ks_t *s, float vel, float pos, float noise)
{
    int n = (int)(s->delay + 0.5f), i, k = (int)(pos * (float)n);
    float prev = 0.0f;
    if (k < 1)
        k = 1;
    for (i = 0; i < n; i++) {
        float x = i < k ? (float)i / (float)k : (float)(n - i) / (float)(n - k);
        int at = s->w - n + i;
        x = x * vel + noise * vel * frand();
        prev += 0.5f * (x - prev);
        if (at < 0)
            at += KS_LEN;
        s->buf[at] += prev;
    }
}

/* ------------------------------------------------------------------ tanpura --- */
static float ks_mem[VX_NSTRING][KS_LEN] VX_POOL;
static ks_t tp[VX_NSTRING];
static float tp_hz[VX_NSTRING];
static const float TP_PAN[VX_NSTRING] = {-0.35f, 0.15f, 0.3f, -0.15f};
static float sa_hz = 130.8128f;
static int temple;                                      /* the periya melam (vx_temple) */
static int32_t temple_t;                                /* samples since it began, to 3 s: the concert's drums rung out */
static int tp_rest;                                     /* the tanpura rung out under the ottu: not computed */
static float lv_tanpura = 0.7f, lv_mridangam = 0.75f, lv_lead = 0.85f, lv_reverb = 0.3f;
/* the leads nearer one loudness, by measure (tests/host/loudness_test.c); a 0 is a 1 */
static const float lead_trim[VX_NLEAD] = {[VX_SLIDE] = 1.68f, [VX_CHITRAVINA] = 1.33f, [VX_SAX] = 1.26f, [VX_JALA] = 1.26f, [VX_SWARA_WOMAN] = 0.84f};
/* A knob from a preset's own place, by t (at most reach either way): where a limit is nearer than that, the knob's whole half
 * goes just as far as the limit, so no stretch of it does nothing. */
static float knob_span(float preset, float t, float reach, float lo, float hi)
{
    return preset + t * fm_clampf(t < 0.0f ? preset - lo : hi - preset, 0.0f, reach);
}

static float tp_first = 0.75f;            /* the first string: mandra Pa, or mandra Ma for a raga without Pa */

static float tp_ratio(int s)              /* first string; two madhya Sa; one mandra Sa */
{
    return s == VX_PA ? tp_first : s == VX_SA_LOW ? 0.5f : 1.0f;
}

void vx_tanpura_first(float ratio) { tp_first = ratio > 0.6f && ratio < 0.8f ? ratio : 0.75f; }
float vx_tanpura_hz(int s) { return s >= 0 && s < VX_NSTRING ? tp_hz[s] : 0.0f; }

void vx_sruti(float hz) { sa_hz = hz > 100.0f ? fm_minf(hz, 300.0f) : 100.0f; }   /* (NaN: the lowest) */

static float drone_control(int i);
volatile practice_meter_t pr_meter;
static practice_t link_settings;
static int linked;
static int levels_on;                    /* the levels have a place to glide from */
void vx_link(const practice_t *p)
{
    linked=p!=0;
    if (p) link_settings=*p;
}
static float pr_hz(const int16_t *v,int s,float sa)
{
    static const float ratios[]={0,.75f,2.f/3,8.f/9,15.f/16,.75f};
    float ratio=!s && v[PR_FIRST]?ratios[v[PR_FIRST]]:tp_ratio(s);
    return sa*ratio*fm_exp2f(v[PR_CENTS+s]/1200.f);
}
static void practice_pluck(int s,float hz,float strength,const int16_t *v);
void vx_tanpura_pluck(int s, float vel)
{
    if (temple)                                         /* (the ottu is the drone) */
        return;
    ks_t *k;
    if (s < 0 || s >= VX_NSTRING)
        return;
    if (linked) {
        const int16_t *v=link_settings.v;
        tp_hz[s]=pr_hz(v,s,sa_hz);
        if (s || v[PR_FIRST]!=5) practice_pluck(s,tp_hz[s],vel,v);
        return;
    }
    k = &tp[s];
    tp_hz[s] = sa_hz * tp_ratio(s) * (s == VX_SA2 ? 1.0007f : 1.0f);   /* a hair apart: the two Sa strings beat */
    ks_tune(k, tp_hz[s], .55f + .27f*drone_control(2), (s == VX_SA_LOW ? 9.0f : 7.0f)*(1+.5f*drone_control(3)));
    k->jaw = 6.0f + 5.0f*drone_control(0);
    if (!(vel > 0.0f))                    /* (NaN too) */
        vel = 0.0f;
    ks_pluck(k, fm_minf(vel, 1.0f) * 0.32f, 0.12f + .085f*drone_control(1), 0.08f);
}

float vx_string_level(int s) { return s >= 0 && s < VX_NSTRING ? fm_clampf(tp[s].env * 6.0f, 0.0f, 1.0f) : 0.0f; }

/* ------------------------------------------------------------------ lead ---
 * VEENA   a plucked Karplus-Strong string whose speaking length follows the pitch (the player pulls the string across
 *         the fret: the tension, and so the period, changes) over the veena's curved bridge (a light jawari).
 * VIOLIN  a bowed waveguide string (McIntyre, Schumacher and Woodhouse; J. O. Smith's bowed string): two delay lines
 *         meet at the bow, whose friction is a stick-slip curve of the velocity difference; the finger is the nut end
 *         and slides with the pitch. A bridge-hill resonance colours it. The rosin (v12): the bow's speed jitters
 *         with it (the string's own noise, -52 dB between partials), a little scratch above 2.7 kHz (both
 *         dull since 25 December 2026: white, they were heard as a hiss);
 *         each stroke lands the bow a little nearer the bridge or the board, so its notch moves.
 * FLUTE   an open pipe, additive (v12; docs/V12_FLUTE_VIOLIN.md): eight harmonics as Carnatic players' held notes measure,
 *         the fundamental strongest, about 5 dB less each two, brightening as the square of the
 *         breath; the jet's noise beside it; a chiff of breath as the note speaks; the low register soft.
 * GUITAR  a steel-string acoustic (v9; docs/GUITAR_RESEARCH.md): the veena's plucked string without its jawari (a
 *         straight saddle: clean, harmonic partials), picked nearer the bridge; two polarisations a hair apart, the
 *         vertical one (pressing on the top) dying fast, the horizontal slow: the guitar's quick fall, then its long
 *         ring; the body's air (A0) and top (T1) resonances near 100 and 200 Hz and a top mode near 400 Hz.
 *         Gamakas as Carnatic guitarists play them: slides and bends, the pitch continuous on the string. */
#define DL_LEN 1024
typedef struct {
    float *buf;
    int w;
} dl_t;

static float dl_read(const dl_t *d, int ia, float fr)   /* `ia + fr` samples ago, 1 .. DL_LEN - 2 (DL_LEN a power
                                                          * of 2; the caller splits it, once for many reads) */
{
    int i1 = (d->w - ia) & (DL_LEN - 1), i0 = (i1 - 1) & (DL_LEN - 1);
    return d->buf[i1] + fr * (d->buf[i0] - d->buf[i1]);   /* between `ia` and `ia + 1` samples ago */
}

static void dl_write(dl_t *d, float x)
{
    d->buf[d->w] = x;
    d->w = (d->w + 1) & (DL_LEN - 1);
}

typedef struct { float b0, b1, b2, a1, a2, z1, z2; } bq_t;
static void bq_bandpass(bq_t *q, float hz, float qv)
{
    float w = FM_TWO_PI * hz / VX_SR, al = fm_sinf(w) / (2.0f * qv), a0 = 1.0f + al;
    q->b0 = al / a0;
    q->b1 = 0.0f;
    q->b2 = -al / a0;
    q->a1 = -2.0f * fm_cosf(w) / a0;
    q->a2 = (1.0f - al) / a0;
}
static float bq_tick(bq_t *q, float x)
{
    float y = q->b0 * x + q->z1;
    q->z1 = fm_flush(q->b1 * x - q->a1 * y + q->z2);
    q->z2 = fm_flush(q->b2 * x - q->a2 * y);
    return y;
}

#define VN_A 0.6f                                       /* the bridge's loss filter: y += a (x - y) */
#define VN_BETA 0.127f                                  /* the bow's place: this much of the length from the bridge */
#define VN_OUT 0.59f   /* (v12: the bowed violin as loud as v11's, -22.6 dBFS rms at vel 1: the rosin and the grip made it 4.6 dB louder) */
#ifndef FL_OUT
#define FL_OUT 0.475f   /* (v12: as loud as v11's flute, -20 dBFS rms at vel 1: the voices' balance kept) */
#endif
#define FL_DARK 0.24f          /* the breath's noise: two lowpasses near 2 kHz */
#ifndef FL_NOISE
#define FL_NOISE 0.05f
#endif
#ifndef FL_REG               /* the register: the low notes soft, the tara strong (about 3 dB an octave) */
#define FL_REG fm_sqrtf(fm_minf(hz, 1175.0f) * (1.0f / 587.33f))   /* (to tara Sa's octave: the flute's top) */
#endif
#ifndef FL_CHIFF
#define FL_CHIFF 0.08f
#endif
#ifndef VN_NOISE
#define VN_NOISE 0.04f
#endif
#ifndef VN_BPOS
#define VN_BPOS 0.025f
#endif
#ifndef VN_GRIP               /* the friction's grip, over the bow's speed: double slips 1 in 1000 (a fixed grip: 11) */
#define VN_GRIP 0.3f
#endif
#ifndef VN_JIT
#define VN_JIT 0.3f
#endif
/* The lead violin's low notes (docs/FLUTE_VIOLIN.md): a string so low kept slipping several times a period, and the
 * bridge hill stood too bright over it. Nothing from VN_LOW_TOP up, all of it at VN_LOW_FULL (C1's Sa) and below. */
#define VN_LOW_TOP 205.0f
#define VN_LOW_FULL 130.8f
#define VN_LOW_A 0.3f         /* the string's loss there (VN_A at the top) */
#define VN_LOW_HILL 0.7f      /* the bridge hill there, of its own */
static float vn_low;          /* 0 .. 1, followed in about 12 ms */
static float ld_mem[5][DL_LEN] VX_POOL;                 /* violin neck, bridge; (the guitar's second polarisation); spare */
static float vn_mem[KS_LEN] VX_POOL;                    /* the veena's string */
static ks_t vn;
/* The player's hand: no two notes are struck, bowed or blown alike. Each note a little stronger or weaker (push, sd 1:
 * about 1 dB) and at a slightly different spot (spot, sd 1); the tone follows as the instrument's does
 * (docs/HAND.md). Its own dice, so no other player's noise moves. */
#define HAND_DB 1.0f
static struct { uint32_t rs; float push, spot; } hand;
static float hand_roll(void)
{
    float a = 0.0f;
    int i;
    for (i = 0; i < 3; i++) {
        hand.rs = hand.rs * 1664525u + 1013904223u;
        a += (float)(hand.rs >> 8) * (1.0f / 8388608.0f) - 1.0f;
    }
    return fm_clampf(a, -2.0f, 2.0f);
}
static int hand_plays(int v)
{
    return v == VX_VIOLIN || v == VX_FLUTE || v == VX_GUITAR || v == VX_NADASWARAM || v == VX_MANDOLIN || v == VX_SAX ||
           v == VX_SLIDE;
}
#include "looks.h"
#include "recital.h"
typedef struct { dl_t neck, bridge; float lp, nz, bo, bt, fn, fb, k, ce, ch, eh[128]; int in, ib, lh, hold, run; uint32_t rs, n; bq_t hill; } bw_t;   /* a bowed string: its two
                     * halves, bridge, body; the rosin's lowpass (nz), the bow's place (bo, gliding to bt), the rosin's
                     * noise stream (rs: its own, so any block size renders the same) */
static void bw_quiet(bw_t *b)            /* a bowed string's bow and ear at rest */
{
    int i;
    b->nz = b->bo = b->bt = b->ce = b->ch = 0.0f;
    b->n = 0, b->hold = b->run = 0;
    for (i = 128; i--;)
        b->eh[i] = 0.0f;
}
static bw_t lb;                                         /* the lead's violin */
typedef struct {
    int cnt, ct, cons, syl;                         /* control count; samples since the syllable; its consonant; the next */
} vo_t;
static struct {
    int voice, on;
    float hz, target, prev;                             /* the pitch now; where this block's glide ends; the last */
    float env, vel;                               /* the bow or breath, 0..1; its level when held */
    float br, brs;                                      /* the nadaswaram's breath asked, and smoothed (30 ms) */
    float fc, fs, frc, frs, fch, fn1, fn2, fn3;              /* the flute: its phasor and its turn a sample, chiff, breath-noise filters */
    float fq[8];                                        /* the flute: its waveform, a polynomial in cos (every 32 samples) */
    int fcnt;
    vo_t vo;                                        /* (v14) the singer */
} ld;
static void vo_reset(void);
/* the accompanying violin (v8): a second bowed string, under the flute only, so on the violin's own delay lines */
static bw_t ab;
static struct { int on; float hz, target, prev, env, vel; } ac;

/* the guitar (v9): its two polarisations on the violin's and the flute's delay lines (never sounding together: one
 * lead at a time, and the accompanying violin follows the flute only), each a pair of DL_LEN lines = KS_LEN */
#define GT_AMP 1.2f                                     /* the pick's strength (level-matched to the veena) */
#define GT_POS 0.18f                                    /* picked about a fifth of the length from the bridge */
#define GT_DETUNE 1.0004f                               /* the vertical polarisation: +0.7 cent (a slow beat) */
#define GT_VSHARE 0.65f                                  /* the pluck's share in the vertical polarisation */
#define GT_VT60 0.25f                                    /* its decay against the horizontal's */
static ks_t gs_h, gs_v;                                     /* horizontal, vertical */
static bq_t gb[3];                                      /* the body: A0 air, T1 top, a higher top mode */
static float gt_dx, gt_dy;                              /* the bridge passes motion, not the pluck's offset */
static float gt_t60(float hz) { return fm_clampf(2600.0f / hz, 3.0f, 12.0f); }
static float gt_a(float hz) { return fm_clampf(0.72f + hz * (1.0f / 5000.0f), 0.72f, 0.86f); }

/* Pick changes the next displacement. Loop loss, body balance and decay follow held notes too. */
typedef struct { float pos, noise, share, bright, body, ring; } gt_colour_t;
static gt_colour_t gt;
/* Aisling, Stephen Cummins, GPL-3.0-only (see LICENSING.md).
 * Adapt render_lead's Fiddle, Chanter and Slide to the Carnatic pitch and
 * articulation envelopes. The lead alone owns the resonators. */
typedef struct {
    int active[VX_NLEAD];
    bq_t air, bridge, nose, cone, top;
    float ph, attack, soft, stop;
    float last, offset;
    int fade;
} ais_t;
static ais_t ais;
static float gt_body, gt_direct, gt_air, gt_top, gt_high;
static float gt_push = 1.0f;
static void guitar_tone(int ch, const float t[4])
{
    static const gt_colour_t style[] = {
        {GT_POS, 0.12f, GT_VSHARE, 0, 0, 1},            /* Steel */
        {0.28f, 0.03f, 0.48f, -0.16f, 0.52f, 1.1f},   /* Finger: over the soundhole */
        {0.065f, 0.16f, 0.74f, 0.13f, -0.55f, 0.9f},  /* Bridge */
        {0.14f, 0.07f, 0.82f, -0.24f, -0.25f, 0.14f}, /* Muted: palm damping */
        {0.095f, 0.14f, 0.56f, 0.09f, 0.15f, 1.45f} /* Slide */
    };
    gt = style[ch];
    gt_push = ch == 3 ? 2.0f : 1.0f;                  /* (the palm takes 9 dB: picked harder) */
    gt.pos *= 1.0f - 0.64f * t[0];
    gt.noise *= 1.0f + 0.7f * t[0];
    gt.bright += (t[1] < 0 ? 0.32f : 0.16f) * t[1];
    gt.body += (0.9f + 0.8f * fm_minf(gt.body, 0.0f)) * t[2];
    gt.ring *= 1.0f + (t[3] < 0 ? 0.78f : 0.6f) * t[3];
}

static void guitar_tune(float hz)
{
    float a = fm_clampf(gt_a(hz) + gt.bright + 0.02f * hand.push, 0.35f, 0.96f), t = gt_t60(hz) * gt.ring;
    gt_body += 0.08f * (gt.body - gt_body);
    gt_direct = 0.62f - 0.16f * gt_body;
    gt_air = 0.55f * (1.0f + gt_body);
    gt_top = 0.45f * (1.0f + gt_body);
    gt_high = 0.25f * (1.0f + 0.6f * gt_body);
    ks_tune(&gs_h, hz, a, t);
    ks_tune(&gs_v, hz * GT_DETUNE, a, t * GT_VT60);
}
static float guitar(float hz)
{
    float s, a = gs_h.a;
    gs_h.delay = fm_clampf(VX_SR / hz - (1.0f - a) / a, 2.0f, (float)(KS_LEN - 4));
    gs_v.delay = fm_clampf(VX_SR / (hz * GT_DETUNE) - (1.0f - a) / a, 2.0f, (float)(KS_LEN - 4));
    s = ks_tick(&gs_h) + ks_tick(&gs_v);
    gt_dy = fm_flush(s - gt_dx + 0.995f * gt_dy);         /* (a DC blocker: the string's offset is not sound) */
    gt_dx = s;
    s = gt_dy;
    if (ais.active[VX_GUITAR]) {
        /* Slide's cone. The picked strings supply its attack and decay. */
        float cone = 0.9f * bq_tick(&ais.cone, s) + 0.6f * bq_tick(&ais.top, s);
        return 0.70f * (0.6f * s + (0.75f + 0.42f * gt_body) * cone);
    }
    return gt_direct * s + gt_air * bq_tick(&gb[0], s) + gt_top * bq_tick(&gb[1], s) + gt_high * bq_tick(&gb[2], s);
}

/* the nadaswaram (v10; docs/NADASWARAM_RESEARCH.md). A conical double reed: in Helmholtz motion the reed is shut for a
 * share of each period that the missing apex of the cone fixes (l0 / (L + l0) = l0 * 2f / c), so the pressure the bore
 * sees is a rectangle of that duty (band-limited: polyBLEP), its partials |sin(pi k d)| / k. The bore and the metal bell
 * shape it: a formant near 1.1 kHz, a broad region near 2.4 kHz, a trough near 1.7 kHz, the tone-hole lattice's cutoff
 * (two lowpasses near 4 kHz), the bell's weak radiation of the lowest partials. Every number below was fitted to the
 * spectrum of Sheik Chinna Moulana's playing (NCAA recital, 1993: 8,256 steady frames; 4.9 dB rms over 0.3-7.5 kHz). */
#define NG_L0 0.139f                                    /* the missing cone, m */
#define NG_LP 14100.0f                                  /* the reed's edges: a first-order lowpass, Hz (full blowing) */
#define NG_NOISE 0.21f     /* breath through the open reed: -48 dB under the strongest partial (the recital's floor, -44,
                            * holds the hall and the ensemble too) */
typedef struct { float ph, lp, hx, hy, wob, shim, fast; int n; bq_t f[5]; } reed_t;   /* f: formant, broad region,
                                                                                         * trough, cutoff x2 */
static reed_t ng, ot, n2;      /* the nadaswaram; the ottu (the same reed and bore, no holes); the second nadaswaram */
static float ot_env;
static void bq_peak(bq_t *q, float hz, float qv, float db)
{
    float A = fm_exp2f(db * (1.0f / 40.0f) * 3.321928f), w = FM_TWO_PI * hz / VX_SR, al = fm_sinf(w) / (2.0f * qv);
    float a0 = 1.0f + al / A;
    q->b0 = (1.0f + al * A) / a0;
    q->b1 = -2.0f * fm_cosf(w) / a0;
    q->b2 = (1.0f - al * A) / a0;
    q->a1 = q->b1;
    q->a2 = (1.0f - al / A) / a0;
}
static void bq_lowpass(bq_t *q, float hz, float qv)
{
    float w = FM_TWO_PI * hz / VX_SR, al = fm_sinf(w) / (2.0f * qv), c = fm_cosf(w), a0 = 1.0f + al;
    q->b0 = q->b2 = (1.0f - c) * 0.5f / a0;
    q->b1 = (1.0f - c) / a0;
    q->a1 = -2.0f * c / a0;
    q->a2 = (1.0f - al) / a0;
}
static void reed_init(reed_t *r)
{
    static const reed_t quiet;            /* (at rest: phase, filters' memory, wander) */
    *r = quiet;
    bq_peak(&r->f[0], 1084.0f, 1.651f, 18.45f);
    bq_peak(&r->f[1], 2419.0f, 0.577f, 20.0f);
    bq_peak(&r->f[2], 1686.0f, 2.027f, -8.26f);
    bq_lowpass(&r->f[3], 4035.0f, 0.5637f);
    bq_lowpass(&r->f[4], 4035.0f, 0.5637f);
}
/* The lead alone. Shorten the closed part of the cycle for a brighter reed,
 * mix the bore resonance and move the bell's radiation cutoff. Timiri suggests
 * the shorter instrument without transposing the player's notes. */
typedef struct { float tip, bore, bell, air, gain; } ng_colour_t;
static ng_colour_t ng_now, ng_goal;
static float ng_force;                                  /* how hard this note is blown: the reed's edges with it */
static void nadaswaram_tone(int ch, const float t[4])
{
    static const ng_colour_t style[] = {
        {NG_L0, 0, 0.8818f, NG_NOISE, 1},          /* original */
        {0.123f, -0.08f, 0.863f, 0.16f, 0.97f},    /* timiri */
        {0.145f, 0.1f, 0.944f, 0.12f, 0.72f},     /* mellow */
        {0.131f, -0.1f, 0.812f, 0.32f, 1.28f},    /* brassy */
        {0.14f, 0.12f, 0.865f, 0.11f, 0.61f} /* Chanter */
    };
    ng_goal = style[ch];
    ng_goal.tip -= (t[0] > 0 ? 0.014f : 0.006f) * t[0];
    ng_goal.bore += 0.40f * t[1];
    ng_goal.bell -= (t[2] > 0 ? 0.074f : 0.044f) * t[2];
    ng_goal.air *= 1.0f + (t[3] > 0 ? 1.5f : 0.8f) * t[3];
    ng_goal.gain *= (1.0f + 0.22f * t[2]) / (1.0f + 0.30f * t[1]);
}

static void nadaswaram_glide(void)
{
    ng_now.tip += 0.06f * (ng_goal.tip - ng_now.tip);
    ng_now.bore += 0.06f * (ng_goal.bore - ng_now.bore);
    ng_now.bell += 0.06f * (ng_goal.bell - ng_now.bell);
    ng_now.air += 0.06f * (ng_goal.air - ng_now.air);
    ng_now.gain += 0.06f * (ng_goal.gain - ng_now.gain);
}

static void nadaswaram_init(void)
{
    reed_init(&ng);
    reed_init(&ot);
    reed_init(&n2);
    ot_env = 0.0f;
}
static float blep(float t, float dt)                    /* a band-limited step's residual (polyBLEP) */
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
/* the reed through the cone, the bell, the bore's formant: e the blowing (0..1), the swell's brightness with it */
static float reed(reed_t *r, float hz, float e, float force)
{
    static const ng_colour_t fixed = {NG_L0, 0, 0.8818f, NG_NOISE, 1};
    const ng_colour_t *c = r == &ng ? &ng_now : &fixed;
    float dt = hz * (1.0f / VX_SR), d = fm_clampf(c->tip * 2.0f * hz * (1.0f / 343.0f), 0.02f, 0.48f), t, y, a;
    int k;
    r->ph += dt;
    if (r->ph >= 1.0f)
        r->ph -= 1.0f;
    if (r == &ng && ais.active[VX_NADASWARAM])
        d = 0.30f + (d - 0.24f) * 0.45f;
    t = r->ph - d;
    if (t < 0.0f)
        t += 1.0f;
    y = (r->ph < d ? 1.0f : -1.0f) + blep(r->ph, dt) - blep(t, dt) - (2.0f * d - 1.0f);
    y += c->air * frand() * (r->ph < d ? 0.3f : 1.0f);  /* breath: through the reed while it is open */
    a = fm_minf(FM_TWO_PI * (1500.0f + (NG_LP - 1500.0f) * e * e * force) * (1.0f / VX_SR), 1.0f);   /* a swell brightens */
    r->lp = fm_flush(r->lp + a * (y - r->lp));
    y = r->lp;
    r->hy = fm_flush(c->bell * (r->hy + y - r->hx));     /* the bell: first-order highpass at 883 Hz */
    r->hx = y;
    y = bq_tick(&r->f[0], r->hy);
    y += c->bore * (y - r->hy);
    for (k = 1; k < 5; k++)
        y = bq_tick(&r->f[k], y);
    if (r == &ng && ais.active[VX_NADASWARAM]) {
        /* Preserve the bore, bell and lip movement. Articulate new notes only. */
        ais.attack = fm_flush(ais.attack * 0.9981f);
        ais.stop += 0.02f * (1.0f - 0.85f * ais.attack - ais.stop);
        y = (y + 0.5f * bq_tick(&ais.nose, y)) * ais.stop;
    }
    return y * e;
}
static float nadaswaram(float hz) { return reed(&ng, hz, ld.env * ld.brs, ng_force) * (0.025f + 0.0382f * ld.vel) * (1.0f + ng.shim) * ng_now.gain; }

static float clamp_hz(float hz, float keep) { return hz == hz ? fm_clampf(hz, 50.0f, 1600.0f) : keep; }

/* A curved bridge contacts the string on one half-cycle. Shape the radiated buzz
 * outside the loop so a hard stroke cannot pull the string sharp. The side strings
 * are damped modes at Sa, the drone fifth (Ma without Pa) and upper Sa, struck with the melody but never bent. */
static struct {
    float pos, noise, loss, ring, contact, side, pair;
    float buzz, mix, both, lp, y[3], prev[3], c[3];
} ve;
static void veena_tone(int ch, const float t[4])
{
    /*                   veena   mellow  metal  chitra */
    static const float pick[] = {0.0f, -0.82f, 0.88f, -0.32f, -0.85f};
    static const float jaw[] = {0.0f, -0.55f, 0.7f, 0.22f, -0.36f};
    static const float tail[] = {0.0f, -0.36f, 0.15f, 0.85f, 0.52f};
    static const float strings[] = {0.0f, -0.18f, 0.22f, 0.78f, 0};
    float j = knob_span(jaw[ch], t[0], 1, -1, 1), p = knob_span(pick[ch], t[1], 1, -1, 1);
    float side = knob_span(strings[ch], t[3], 1, -1, 1);
    ve.pos = 0.14f - p * (p > 0 ? 0.105f : 0.24f);
    if (ch == VX_AISLING)
        ve.pos = 0.40f - 0.22f * t[1]; /* Harp pluck apex */
    ve.noise = 0.05f + p * (p > 0 ? 0.085f : 0.045f);
    ve.loss = 0.62f + 0.24f * j;
    ve.contact = fm_maxf(j, 0);
    ve.ring = 1.0f + 0.76f * knob_span(tail[ch], t[2], 1, -1, 1);
    ve.side = fm_fabsf(side);
    ve.pair = fm_maxf(side, 0);              /* left: Sa only; right: all three */
}
static void veena_tune(float hz)
{
    ks_tune(&vn, hz, ve.loss, fm_clampf(900.0f / hz, 3.5f, 8.0f) * ve.ring);
}

static void veena_pluck(float vel)
{
    int k;
    ks_pluck(&vn, 1.1f * vel, ve.pos, ve.noise);
    for (k = 0; k < 3; k++) {
        float w = FM_TWO_PI * sa_hz * (k == 1 ? 2.0f * tp_first : k == 0 ? 1.0f : 2.0f) / VX_SR;
        ve.c[k] = 2.0f * 0.99991f * fm_cosf(w);
        /* Change velocity, keeping displacement continuous across repeated plucks. */
        ve.prev[k] = 0.5f * ve.c[k] * ve.y[k] - fm_maxf(0.115f * vel - fm_fabsf(ve.y[k]), 0) * fm_sinf(w);
    }
}

static float veena_tick(void)
{
    float y = ks_tick(&vn);
    int k;
    ve.buzz = fm_flush(ve.buzz + 0.005f * (ve.contact - ve.buzz));
    ve.mix = fm_flush(ve.mix + 0.005f * (ve.side - ve.mix));
    ve.both = fm_flush(ve.both + 0.005f * (ve.pair - ve.both));
    ve.lp = fm_flush(ve.lp + 0.03f * (y - ve.lp));
    y += ve.buzz * (fm_maxf(y - 1.35f * ve.lp, 0) - 0.32f * (y - ve.lp));
    for (k = 0; k < 3; k++) {
        float next = ve.c[k] * ve.y[k] - 0.99982f * ve.prev[k];
        ve.prev[k] = ve.y[k];
        ve.y[k] = fm_flush(next);
        y += (k ? ve.both : ve.mix) * next;
    }
    return y;
}

/* The contour stays in the composer's octave. Change register even on a held note, without a new attack. */
static float flute_reg;
static int fl_rest;                                     /* a note after a rest, still speaking */
/* Gains set once per edit. HOLLOW favours odd partials above the fundamental. Cap the
 * combined boost to keep the hardest-blown notes balanced with the rest of the concert. */
static float fl_weight[8], fl_air, fl_dark, fl_chiff, fl_blow, fl_bloom, fl_step[8];
static void flute_tone(int ch, const float t[4])
{
    /*                     venu  rich  bass  airy */
    static const float edge[] = {1, 2, 0.55f, 0.7f, 1};
    static const float air[] = {1, 1, 2.9f, 10.5f, 1};
    /* more breath is lower breath, beside the tone: over 3 kHz it is only hiss (heard on large speakers, 25 December 2026) */
    static const float dark[] = {FL_DARK, FL_DARK, 0.14f, 0.07f, FL_DARK};
    static const float attack[] = {1, 1.8f, 1, 0.8f, 1.2f};
    float open = fm_maxf(t[0], 0.0f);
    float bright = edge[ch] * (1.0f + 0.65f * t[1]);
    int k;
    fl_weight[0] = ch == 2 ? 1.414214f : 1.0f;   /* undo the octave's 3 dB drop in FL_REG */
    for (k = 1; k < 8; k++) {
        float hollow = 1.0f + (k & 1 ? -0.55f : 0.55f) * t[3];
        fl_weight[k] = fl_weight[0] * fm_minf(2.4f, bright * hollow);
    }
    fl_air = FL_OUT * FL_NOISE * air[ch] * (1.0f + (t[0] > 0.0f ? 3.0f : 0.7f) * t[0]);
    fl_dark = dark[ch] * (1.0f - 0.5f * open);
    fl_chiff = FL_OUT * FL_CHIFF * attack[ch] * (1.0f + (t[2] > 0.0f ? 0.6f : 0.95f) * t[2]);
}

/* The lead violin: colour the signal leaving the bridge. Keep the string's
 * friction and the half-period detector independent of the body response. */
typedef struct { float stroke, edge, rosin, body, wood; } vn_colour_t;
static vn_colour_t vn_now, vn_goal;
static float vn_gain, vn_noise, vn_edge, vn_lp, vn_light;   /* light: a light bow's duller tone */
static bq_t vn_mid;

static void violin_tone(int ch, const float t[4])
{
    static const vn_colour_t style[] = {
        {0, 0, 0, 0, 0},                           /* Classic: original bridge */
        {0.30f, 0.05f, 0.10f, 0.95f, 0.75f},      /* Concert */
        {-0.32f, -0.45f, -0.45f, 0.62f, 0.98f},    /* Mellow */
        {0.85f, 0.8f, 0.55f, 0.82f, 0.12f},       /* Brisk */
        {0, 0, 0, 0, 0} /* Fiddle */
    };
    vn_goal = style[ch];
    vn_goal.stroke += 0.85f * t[0];
    vn_goal.edge += 0.8f * t[1];
    vn_goal.rosin += (t[2] > 0 ? 3.5f : 0.85f) * t[2];
    vn_goal.body += 0.62f * t[3];
    vn_goal.wood += 0.35f * t[3];
}

/* The solo and accompanying violins never play together. Reuse the body
 * filters, while keeping separate bow, noise and attack state for each role. */
static struct {
    float level, target, attack, last, offset;
    int custom, fiddle, fade;
} backing;

void vx_backing(int ch, const float turned[4], int level)
{
    if (!vx_has_violin(ld.voice))
        return;
    float t[4];
    int plain = !ch && !turned[0] && !turned[1] && !turned[2] && !turned[3];
    ch = look_wear(1, VX_VIOLIN, ch, turned, t);
    int use_fiddle = ch == VX_AISLING;
    if (backing.fiddle != use_fiddle && ac.on)
        backing.fade = 128;
    backing.fiddle = use_fiddle;
    backing.custom = !plain;
    backing.target = fm_clampf((float)level * 0.02f, 0, 2);
    if (!ac.on && ac.env < 1e-4f)
        backing.level = backing.target;
    violin_tone(ch, t);
    if (!backing.custom || (!ac.on && ac.env < 1e-4f))
        vn_now = vn_goal;
}

static void violin_glide(const bw_t *b)
{
    float low = fm_clampf((VN_LOW_TOP - ld.hz) * (1.0f / (VN_LOW_TOP - VN_LOW_FULL)), 0.0f, 1.0f);
    vn_low = ld.env < 1e-3f || fm_fabsf(low - vn_low) < 1e-4f ? low : vn_low + 0.06f * (low - vn_low);
    float attack = fm_maxf(0.0f, 1.0f - (float)b->n * (1.0f / 4400.0f));
    float phase = fm_minf(1.0f, (float)b->n * (1.0f / 26000.0f) * (1.0f + 8.0f * b->bt));
    /* Every 32 samples, about 12 ms to follow an edit. */
    vn_now.stroke += 0.06f * (vn_goal.stroke - vn_now.stroke);
    vn_now.edge += 0.06f * (vn_goal.edge - vn_now.edge);
    vn_now.rosin += 0.06f * (vn_goal.rosin - vn_now.rosin);
    vn_now.body += 0.06f * (vn_goal.body - vn_now.body);
    vn_now.wood += 0.06f * (vn_goal.wood - vn_now.wood);
    /* A bow settles after its bite, then opens out on a sustained stroke. */
    vn_noise = VN_NOISE * fm_maxf(0.15f, 1.0f + vn_now.rosin);
    vn_edge = 1.1f + 0.95f * vn_now.edge;
    vn_gain = (1.0f - 0.21f * fm_fabsf(vn_now.body) - 0.10f * fm_fabsf(vn_now.edge) - 0.085f * fm_fabsf(vn_now.stroke))
              * (1.0f + vn_now.stroke * attack * 0.28f + vn_now.wood * phase * (1.0f - phase) * 0.38f);
}

static float bow(bw_t *b, float hz, float env, float vel);
/* The lead flute and violin (docs/FLUTE_VIOLIN.md): the pipe and the string, with a player's unsteadiness.
 * A living hand: pitch and level wander a little, at random, never a vibrato (a kampita is the raga's to give). The
 * violin's body: its air and its two first wood resonances. The flute's breath, coloured by the pipe it blows. */
static struct {
    int n;
    uint32_t rs;
    float place, wob, shim, tint[2];     /* the bow's place, the pitch, the level, the 2nd and 3rd harmonics, wandering */
    float bite;                          /* 1 as a stroke or a breath begins, gone in ~40 ms */
    float over[3], lift, bend, swell, tide;      /* the flute's overtones; 1 + shim, 1 + wob */
    bq_t body[3];
} live;
#define LIVE_PLACE 0.1f       /* the bow drifts along the string within a stroke (sd 1.1 %): no harmonic stays silent */
#define LIVE_BITE 0.5f        /* the rosin rougher as a stroke bites */
static void live_drift(float *x, float amount) { *x = fm_flush(*x + 0.07f * (amount * lrand(&live.rs) - *x)); }
static void live_wander(int bow_)            /* every 128 samples, only while one of these plays: a drift of about 25 ms, sd 0.11 of the amount */
{
    live_drift(&live.wob, 0.011f);                         /* (about 2 cents) */
    live_drift(&live.shim, bow_ ? 0.25f : 0.4f);
    live.lift = 1.0f + live.shim;
    live.bend = 1.0f + live.wob;
    live.bite = fm_flush(live.bite * 0.93f);
    if (bow_) {
        live_drift(&live.place, LIVE_PLACE);
        return;
    }
    live.tide = fm_flush(live.tide + 0.010f * (2.2f * lrand(&live.rs) - live.tide));   /* the breath's own swell: ~0.3 s, 0.8 dB */
    live.swell = 1.0f + live.tide;
    live_drift(&live.tint[0], 0.8f);
    live_drift(&live.tint[1], 0.8f);
    live.over[0] = (1.0f + live.tint[0]) * (1.0f + 1.6f * live.bite);     /* the octave speaks first */
    live.over[1] = (1.0f + live.tint[1]) * (1.0f + 0.8f * live.bite);
    live.over[2] = 1.0f + 0.5f * live.tint[0];
}
static void live_reset(void)
{
    for (int k = 0; k < 3; k++)
        live.body[k].z1 = live.body[k].z2 = 0.0f;
    live.lift = live.bend = live.swell = 1.0f, live.tide = 0.0f;
    live.over[0] = live.over[1] = live.over[2] = 1.0f;
    live.place = live.wob = live.shim = live.tint[0] = live.tint[1] = live.bite = 0.0f;
    live.n = 0;
}
#include "family.h"

static void swara_tone(int voice,int ch,const float t[4]);
static void swara_begin(int fresh);
static void swara_reset(void);
static void swara_free(int on);

void vx_tone(int voice, int ch, const float turned[4])
{
    float t[4];
    const look_t *was = dress[0].l;
    if ((unsigned)voice >= VX_NLEAD)
        return;
    ch = look_wear(0, voice, ch, turned, t);
    pn_tines = voice == VX_KEYS && dress[0].l == &LOOK[VX_KEYS][4];
    if (was != dress[0].l && ld.on)
        ais.fade = 128;                    /* (joined to where the last preset was) */
    if (vx_singer(voice)) { swara_tone(voice,ch,t); return; }
    if (voice >= VX_KEYS) { family_tone(voice,ch,t); return; }
    if (voice >= VX_MANDOLIN) { recital_tone(voice,ch,t); return; }
    if (voice == ld.voice && ais.active[voice] != (ch == VX_AISLING) && ld.on)
        ais.fade = 128;
    ais.active[voice] = ch == VX_AISLING;
    if (voice == VX_GUITAR) {
        guitar_tone(ch, t);
    } else if (voice == VX_VEENA) {
        veena_tone(ch, t);
    } else if (voice == VX_VIOLIN) {
        violin_tone(ch, t);
    } else if (voice == VX_FLUTE) {
        flute_reg = ch == 2 ? 0.5f : 1.0f;
        flute_tone(ch, t);
    } else if (voice == VX_NADASWARAM) {
        nadaswaram_tone(ch, t);
    }
}

static float lead_register(float hz)
{
    return ld.voice == VX_FLUTE ? hz * flute_reg : hz;
}

void vx_lead(int v)
{
    v = v < 0 ? 0 : v >= VX_NLEAD ? VX_NLEAD - 1 : v == VX_VOCAL ? VX_SWARA : v;
    if (v != ld.voice) {
        live_reset();
        swara_reset();
        family = (family_state_t){0};
        bowls_reset();
        piano_reset();
        synth_reset();
        solo = (solo_t){0};
        sax_reset();
        fx = (effect_t){0};
        for (int j=0;j<7;j++) sympathetic_bank[j].z1=sympathetic_bank[j].z2=0;
        int i, k;
        for (k = 0; k < 5; k++)
            for (i = 0; i < DL_LEN; i++)
                ld_mem[k][i] = 0.0f;
        for (i = 0; i < KS_LEN; i++)
            vn_mem[i] = 0.0f;
        vn.lp = vn.last = vn.env = 0.0f;
        ve.lp = ve.buzz = ve.mix = ve.both = 0.0f;
        for (k = 0; k < 3; k++)
            ve.y[k] = ve.prev[k] = 0.0f;
        ld.env = 0.0f;
        lb.lp = lb.hill.z1 = lb.hill.z2 = ab.lp = ab.hill.z1 = ab.hill.z2 = 0.0f;
        bw_quiet(&lb), bw_quiet(&ab);
        vn_mid.z1 = vn_mid.z2 = vn_lp = 0.0f;
        backing.level = backing.target = 1;
        backing.last = backing.attack = backing.offset = 0;
        backing.custom = backing.fiddle = backing.fade = 0;
        ais.fade = ais.last != 0.0f ? 128 : 0;           /* (a note cut off by the change: joined, or it clicks) */
        ais.ph = ais.attack = ais.soft = ais.stop = 0;
        ais.air.z1 = ais.air.z2 = ais.bridge.z1 = ais.bridge.z2 = 0;
        ais.nose.z1 = ais.nose.z2 = ais.cone.z1 = ais.cone.z2 = ais.top.z1 = ais.top.z2 = 0;
        if (vx_has_violin(ld.voice))
            vn_goal = (vn_colour_t){0};
        vn_now = vn_goal;
        gs_h.lp = gs_h.last = gs_h.env = gs_v.lp = gs_v.last = gs_v.env = gt_dx = gt_dy = 0.0f;
        for (k = 0; k < 3; k++)
            gb[k].z1 = gb[k].z2 = 0.0f;
        reed_init(&ng);
        ng_now = ng_goal;
        reed_init(&n2);
        vo_reset();
        ld.on = ac.on = 0;
        ac.env = 0.0f;
    }
    ld.voice = v;
}

void vx_lead_on(float hz, float vel)
{
    hz = clamp_hz(hz, ld.prev);
    vel = vel > 0.0f ? fm_minf(vel, 1.0f) : 0.0f;       /* (NaN: 0) */
    if (vel <= 0.0f)
        return;
    hand.push = hand.spot = 0.0f;
    if (hand_plays(ld.voice)) {
        hand.push = hand_roll(), hand.spot = hand_roll();
        vel = fm_minf(vel * fm_expf(0.1151f * HAND_DB * hand.push * (ld.voice == VX_VIOLIN ? 0.5f : 1.0f)), 1.0f);   /* (the bow's
                                                * weight and its speed both follow: half does) */
    }
    ld.target = ld.prev = hz;
    ld.hz = lead_register(hz);
    ld.vel = vel;
    int fresh = !ld.on && ld.env < 0.1f;
    if (ld.on && (ld.voice == VX_SAX || ld.voice == VX_HARMONIUM || ld.voice == VX_FUSION || ld.voice == VX_SYNTH)) ais.fade = 128;      /* (the dip and the
                                                * reed's next register begin at once: joined, or they tick) */
    look_strike(0);
    ais.attack = 1.0f;
    live.bite = 1.0f, live.n = 0;
    if (ld.voice >= VX_KEYS && ld.voice<=VX_FUSION) family.transient=1;
    if (ld.voice == VX_SYNTH) synth_strike();
    if (ld.voice == VX_KEYS) piano_strike(hz, vel, colour_bank[0].k);
    if (ld.voice == VX_JALA) bowls_note(hz, vel, colour_bank[VX_JALA - VX_KEYS].k);
    if (ld.voice == VX_SAX)
        sax_attack(hz, vel, !ld.on && ld.env < 0.1f);
    if (ld.voice == VX_MANDOLIN || ld.voice == VX_CHITRAVINA)
        string_attack(ld.voice,hz,vel);
    else if (ld.voice == VX_VEENA) {
        veena_tune(hz);
        veena_pluck(vel);
    } else if (ld.voice == VX_GUITAR || ld.voice == VX_SLIDE) {
        gt_body = gt.body;
        guitar_tune(hz);
        float pos = gt.pos * (1.0f + 0.16f * hand.spot), rough = gt.noise * (1.0f + 0.3f * hand.push);
        ks_pluck(&gs_h, (1.0f - gt.share) * GT_AMP * vel * gt_push, pos, rough);
        ks_pluck(&gs_v, gt.share * GT_AMP * vel * gt_push, pos, rough);
    } else if (ld.voice == VX_NADASWARAM) {
        ng.fast = ld.on || ld.env > 0.1f ? 1.0f : 0.0f;  /* in a phrase: tongued; from silence: a swell */
        if (ld.on)
            ld.env *= 0.6f + 0.1f * hand.spot;                             /* (measured: note changes dip ~3 dB, < 10 ms) */
    } else if (ld.on)
        ld.env *= 0.6f + 0.1f * hand.spot;                                 /* a bow change, a tongued note: a short dip */
    if (ld.voice == VX_VIOLIN || ld.voice == VX_ELECTRIC || ld.voice == VX_VIOLA)
        lb.bt = VN_BPOS * xrand(&lb.rs), lb.n = 0, lb.hold = 1102, lb.run = 0;                    /* each bow lands a little nearer the bridge or the board */
    if (ld.voice == VX_VIOLIN)
        vn_light = fm_clampf(2.2f * (0.76f - vel), 0.0f, 0.6f);
    if (ld.voice == VX_NADASWARAM) {
        ng_force = vel * (1.0f / 0.76f) * vel * (1.0f / 0.76f);
        ng_force = fm_minf(ng_force * ng_force, 1.3f);
    }
    if (ld.voice == VX_FLUTE && fresh)
        fl_rest = 1, fl_bloom = 0.0f;
    if (ld.voice == VX_FLUTE)
        ld.fch = (ld.on ? 0.5f : 1.0f) * (1.0f + 0.25f * hand.spot), ld.fcnt = 0;
    if (vx_singer(ld.voice)) swara_begin(fresh);
    ld.on = 1;
}

void vx_lead_pitch(float hz) { ld.target = clamp_hz(hz, ld.target); }
void vx_lead_breath(float b) { ld.br = b == b ? fm_clampf(b, 0.3f, 1.0f) : ld.br; }
void vx_lead_off(void) { ld.on = 0; }
void vx_lead_roll(float pulse, float len) { jt.pulse = pulse, jt.left = len; }
void vx_lead_syll(int c) {
    swara_free(0);
    ld.vo.syl = c == 'S' || c == 'R' || c == 'G' || c == 'M' || c == 'P' || c == 'D' || c == 'N' ? c : 0; }

void vx_acc_on(float hz, float vel)
{
    hz = clamp_hz(hz, ac.prev);
    vel = vel > 0.0f ? fm_minf(vel, 1.0f) : 0.0f;
    if (vel <= 0.0f || (ld.voice != VX_NADASWARAM && !vx_has_violin(ld.voice)))   /* (the lead's violin; the
                                                                               * nadaswaram's partner) */
        return;
    ac.hz = hz;
    ac.target = ac.prev = hz, ab.n = 0, ab.hold = 1102, ab.run = 0;   /* (the string's length anew at once; the ear
                                                                             * waits out the stroke's start) */
    ac.vel = vel;
    backing.attack = 1;
    if (ld.voice == VX_NADASWARAM)
        n2.fast = ac.on || ac.env > 0.1f ? 1.0f : 0.0f;  /* tongued in a phrase; from silence a swell */
    if (ac.on)
        ac.env *= 0.6f;                                 /* a bow change; a tongued note */
    look_strike(1);
    ac.on = 1;
}
void vx_acc_pitch(float hz) { ac.target = clamp_hz(hz, ac.target); }
void vx_acc_off(void) { ac.on = 0; }
float vx_lead_hz(void) { return ld.hz; }
float vx_acc_hz(void) { return ac.hz; }

static float bowtable(float dv, float k)
{
    float y = fm_fabsf((dv + 0.001f) * k) + 0.75f;
    if (y <= 1.0f)                                      /* (sticking: 1 / y^4 >= 1, the friction's cap; no divide) */
        return 1.0f;
    y *= y;
    return 1.0f / (y * y);
}

/* the bridge's motion through the body: A0 280 Hz, B1- 460, B1+ 555, the bridge hill (measured violins: docs/FLUTE_VIOLIN.md) */
static float violin2(bw_t *b, float br, float hiss)
{
    static const float g[5] = {0.35f, 2.16f, 0.57f, 0.80f, 0.69f};
    float edge = fm_maxf(vn_now.edge, 0.0f), rosin = fm_maxf(vn_now.rosin, 0.0f), mid = bq_tick(&vn_mid, br);
    float hill = g[1] * (1.0f - (1.0f - VN_LOW_HILL) * vn_low);
    float y = g[0] * br + hill * (1.0f + 0.7f * vn_now.edge) * bq_tick(&b->hill, br)
              + (g[2] * bq_tick(&live.body[0], br) + g[3] * bq_tick(&live.body[1], br) + g[4] * bq_tick(&live.body[2], br));
    y += vn_noise * (0.6f + 1.2f * live.bite) * (1.0f + 0.3f * rosin) * hiss;
    vn_lp = fm_flush(vn_lp + 0.27f * (y - vn_lp));         /* the presets' and knobs' body and wood, as the first violin had */
    y += vn_now.body * (2.0f * mid - 0.17f * y) + (vn_now.wood * 0.64f + vn_light) * (vn_lp - y);
    return y * vn_gain / (1.0f + 0.6f * edge * edge);
}

/* lead: the lead violin; else the accompanist, plainer and cheaper. Always inlined with a constant, so each runs only its own */
static float lb_a = VN_A;     /* the lead string's loss now */
static inline __attribute__((always_inline)) float bow_string(bw_t *b, float hz, float env, float vel, int lead)
{
    float nut, br, brf, dv, f, r, jit, scratch;
    float a = lead ? lb_a : VN_A;
    int violin = lead || b == &ab;        /* (the viola and the electric violin come here too, as they were) */
    if ((b->n++ & 7) == 0) {   /* the string's length and the bow's place: every 8 samples (a glide's step under a
                                * cent; the bow glides to its place in ~50 ms, no click) */
        float total, db, dn;
        if (lead)
            a = VN_A + (VN_LOW_A - VN_A) * vn_low, lb_a = a;
        total = VX_SR / hz - (1.0f - a) / a + (lead ? 0.25f * vn_low : 0.0f);   /* (the duller string sounded 0.7 cent sharp) */
        b->bo = fm_flush(b->bo + 0.004f * (b->bt - b->bo));
        b->k = VN_GRIP / (0.03f + 0.2f * vel);              /* the bow's weight with its speed (Schelleng: the
                                                               * string's motion the same at every speed) */
        db = total * (VN_BETA + b->bo);
        if (lead)
            db += total * live.place;
        dn = total - db;
        b->in = (int)dn, b->ib = (int)db;                     /* (the reads: whole samples ago and the fraction) */
        b->fn = dn - (float)b->in, b->fb = db - (float)b->ib;
        b->lh = (int)(total * 0.125f + 0.5f);                 /* (half a period, in the ear's samples: every 4th) */
    }
    nut = -dl_read(&b->neck, b->in, b->fn);
    br = dl_read(&b->bridge, b->ib, b->fb);
    if ((b->n & 3) == 0) {   /* (lh <= 110: the pitch is held to 50 Hz and over) */   /* the player's ear: the string at the bridge against itself half a period
                                             * ago (every 4th sample, ~23 ms). Helmholtz motion (one slip a period) is
                                             * opposite there (-0.5); a double slip (the octave sounding) the same. Held
                                             * 25 ms, past a stroke's first 100 ms: the bow eases toward the bridge,
                                             * where the string keeps its note (as a violinist's does) */
        int w = (int)(b->n >> 2) & 127;
        b->ce += (1.0f / 256.0f) * (br * br - b->ce);
        b->ch += (1.0f / 256.0f) * (br * b->eh[(w - b->lh) & 127] - b->ch);
        b->eh[w] = br;
        if (b->hold > 0)
            b->hold--;
        else if (!(b->ch > 0.75f * b->ce && b->ce > 1e-6f))
            b->run = 0;
        else if (++b->run >= 276)
            b->bt = -VN_BPOS, b->hold = 4410, b->run = 0;
    }
    b->lp += a * (br - b->lp);
    brf = -0.97f * fm_flush(b->lp);
    r = lrand(&b->rs);
    b->nz += 0.35f * (r - b->nz);                             /* (~2.7 kHz: below it the string's, above it the rosin's) */
    scratch = r - b->nz, jit = VN_JIT * r;
    if (violin)                           /* the hair's roughness is dull: white, the string rang with it as a hiss (any less
                                           * of it and the string slips to the octave: tone_test 42.6) */
        jit = 0.65f * VN_JIT * b->nz * (1.0f + 0.5f * fm_maxf(-1.0f, vn_now.rosin)), scratch *= 0.15f;
    if (lead)
        jit *= 1.0f + LIVE_BITE * live.bite;
    dv = (0.03f + 0.2f * vel) * env * (1.0f + jit) - (nut + brf);
    f = dv * bowtable(dv, b->k);
    dl_write(&b->neck, brf + f);
    dl_write(&b->bridge, nut + f);
    if (lead)
        return violin2(b, br, env * scratch) * (0.45f + 0.55f * vel) * (1.0f + 0.24f * vn_low);   /* (as loud as it was) */
    if (b == &lb || backing.custom) {
        float hill = bq_tick(&b->hill, br);
        float body = bq_tick(&vn_mid, br);
        float tone = br * 0.7f + hill * vn_edge + vn_noise * env * scratch;
        vn_lp = fm_flush(vn_lp + 0.27f * (tone - vn_lp));
        tone += vn_now.body * (1.35f * body - 0.17f * tone) + vn_now.wood * (vn_lp - tone) * 0.64f;
        return tone * (0.45f + 0.55f * vel) * vn_gain;
    }
    return (br * 0.7f + bq_tick(&b->hill, br) * 1.1f + VN_NOISE * env * scratch) * (0.45f + 0.55f * vel);   /* bow weight with speed */
}
static float bow(bw_t *b, float hz, float env, float vel) { return bow_string(b, hz, env, vel, 0); }
static __attribute__((noinline)) float bow_lead(float hz, float env, float vel) { return bow_string(&lb, hz, env, vel, 1); }

/* ------------------------------------------------------------------ the singer --- */
static void vo_reset(void)
{
    ld.vo = (vo_t){0};
}

#include "swara_voice.h"

static float fiddle(float hz, float env, float vel, float *attack, uint32_t *rs)
{
    float dt = hz * (1.0f / VX_SR), p = ais.ph, x, hiss;
    ais.ph += dt;
    if (ais.ph >= 1.0f)
        ais.ph -= 1.0f;
    *attack = fm_flush(*attack * 0.9981f);
    hiss = (0.04f + 0.35f * *attack) * (1.0f + 0.8f * vn_now.rosin);
    x = 2.0f * p - 1.0f - blep(p, dt) + hiss * p * p * lrand(rs);
    x += (0.5f + 0.55f * vn_now.body) * bq_tick(&ais.air, x)
         + (0.08f + 0.18f * vn_now.edge) * bq_tick(&ais.bridge, x);
    ais.soft = fm_flush(ais.soft + (0.30f + 0.18f * vn_now.edge) * (x - ais.soft));
    return 0.215f * ais.soft * env * vel * vn_gain;
}

static float backing_violin(float hz)
{
    float y;
    if (backing.custom && (ab.n & 31) == 0)
        violin_glide(&ab);
    if (backing.fiddle) {
        ab.n++;
        y = fiddle(hz, ac.env, ac.vel, &backing.attack, &ab.rs) / VN_OUT;
    } else
        y = bow(&ab, hz, ac.env, ac.vel);
    if (backing.fade) {
        if (backing.fade == 128)
            backing.offset = (backing.last - y) * (1.0f / 128);
        y += backing.offset * (float)backing.fade--;
    }
    backing.last = y;
    if (backing.level != backing.target) {
        backing.level += (backing.target - backing.level) * 0.005f;
        if (fm_fabsf(backing.target - backing.level) < 0.0001f)
            backing.level = backing.target;
    }
    return y * backing.level;
}

static float lead(float hz)
{
    if (vx_singer(ld.voice)) return swara_sample(hz);
    if (ld.voice >= VX_KEYS) return family_sound(ld.voice,hz);
    if (ld.voice >= VX_MANDOLIN) {
        if (ld.voice != VX_SAX) return string_sound(ld.voice,hz);
        ld.env = fm_flush(ld.env+((ld.on ? 1.0f : 0.0f)-ld.env)*(ld.on ? .0011f : .0012f));
        ld.brs += (ld.br-ld.brs)*.00085f;
        return sax_sound(hz,ld.env,ld.vel,ld.brs);
    }
    if (ld.voice == VX_VEENA) {
        vn.delay = fm_clampf(VX_SR / hz - (1.0f - vn.a) / vn.a, 2.0f, (float)(KS_LEN - 4));
        return veena_tick();
    }
    if (ld.voice == VX_GUITAR)
        return guitar(hz);
    if (ld.voice == VX_NADASWARAM) {   /* a phrase swells in (measured: 10-90 % in 165 ms); a tongued note dips and
                                        * returns in 10 ms; let go, the reed stops in about 25 ms */
        float up = ng.fast > 0.5f ? 1.0f / (0.010f * VX_SR) : 1.0f / (0.075f * VX_SR);
        ld.env += ((ld.on ? 1.0f : 0.0f) - ld.env) * (ld.on ? up : 1.0f / (0.025f * VX_SR));
        if (ld.env > 0.95f)
            ng.fast = 0.0f;
        ld.brs = fm_flush(ld.brs + (ld.br - ld.brs) * (1.0f / (0.03f * VX_SR)));
        if (++ng.n >= 32) {            /* a living breath: the pitch wanders ~5 cents, the level ~1.5 dB (measured) */
            ng.n = 0;
            nadaswaram_glide();
            ng.wob = fm_flush(ng.wob + 0.018f * (0.052f * frand() - ng.wob));
            ng.shim = fm_flush(ng.shim + 0.018f * (1.09f * frand() - ng.shim));
        }
        return nadaswaram(hz * (1.0f + ng.wob));
    }
    ld.env += ((ld.on ? 1.0f : 0.0f) - ld.env) * (ld.on ? (ld.voice == VX_FLUTE ? (fl_rest ? 0.0006f : 0.002f) : 0.0006f) : 0.0012f);
    if (fl_rest && ld.env > 0.9f)
        fl_rest = 0;
    ld.brs = fm_flush(ld.brs + (ld.br - ld.brs) * (1.0f / (0.03f * VX_SR)));   /* (the flute's breath; 30 ms) */
    if (ld.voice == VX_VIOLIN) {
        if ((lb.n & 31) == 0) {
            violin_glide(&lb);
            if ((live.n++ & 3) == 0)
                live_wander(1);
        }
        if (ais.active[VX_VIOLIN]) {
            lb.n++;
            return fiddle(hz, ld.env, ld.vel, &ais.attack, &lb.rs);
        }
        return bow_lead(hz * live.bend, ld.env * live.lift, ld.vel) * VN_OUT;
    }
    {   /* flute: an open pipe, additive. Its overtones by register, as Carnatic players' held notes measure (docs/
         * FLUTE_VIOLIN.md): a low note richer, a high one nearly pure; fewer of them blown softly. The breath's noise under
         * it falls away above 2 kHz, follows the blowing, and leads as a note speaks */
        static const float REG[3][8] = {{1.0f, 0.224f, 0.120f, 0.100f, 0.040f, 0.030f, 0.016f, 0.014f},    /* 330 Hz */
                                        {1.0f, 0.224f, 0.0708f, 0.0708f, 0.0178f, 0.0178f, 0.0063f, 0.0050f},   /* 587 */
                                        {1.0f, 0.085f, 0.020f, 0.008f, 0.0025f, 0.0018f, 0.001f, 0.001f}};  /* 950 */
        static const float SOFT[8] = {1.0f, 0.40f, 0.22f, 0.22f, 0.09f, 0.09f, 0.05f, 0.04f};      /* of those, blown softly */
        float s = 0.0f, n, ph, s1;
        int k;
        if ((ld.fcnt++ & 31) == 0) {   /* the weights move with the breath (30 ms) and the pitch: every 32 samples */
            /* sin(kx) = sin x U(k-1)(cos x): the eight harmonics one polynomial in cos x, its coefficients here */
            static const float U[8][8] = {{1}, {0, 2}, {-1, 0, 4}, {0, -4, 0, 8}, {1, 0, -12, 0, 16}, {0, 6, 0, -32, 0, 32},
                                          {-1, 0, 24, 0, -80, 0, 64}, {0, -8, 0, 80, 0, -192, 0, 128}};
            if ((live.n++ & 3) == 0)
                live_wander(0);
            hz *= live.bend;
            fl_bloom += (1.0f / 220.0f) * ((ld.on ? 1.0f : 0.0f) - fl_bloom);          /* (the tone opens over ~150 ms) */
            float br = ld.env * ld.brs * ld.vel * live.swell * (1.15f + 0.25f * fl_bloom), reg = FL_REG * FL_OUT * ld.vel * live.lift * live.swell, w;   /* (the spectrum at vel 0.7, the
                                                     * alapana's; brightness grows as the square: soft, nearly a sine) */
            float at = hz < 587.0f ? fm_clampf((hz - 330.0f) * (1.0f / 257.0f), 0.0f, 1.0f) : 1.0f + fm_minf((hz - 587.0f) * (1.0f / 363.0f), 1.0f);
            float aim[8];
            int row = at < 1.0f ? 0 : 1, p;
            at -= (float)row;
            for (p = 0; p < 8; p++)
                aim[p] = 0.0f;
            for (k = 0; k < 8; k++) {   /* (all eight inside the band: the pitch is held to 1600 Hz, 8 x 1600 < 0.45 SR) */
                w = (REG[row][k] + (REG[row + 1][k] - REG[row][k]) * at) * (SOFT[k] + (1.0f - SOFT[k]) * br * br) * reg * fl_weight[k];
                if (k)                               /* the overtones speak first, then wander on their own */
                    w *= live.over[k < 3 ? k - 1 : 2];
                if (ais.active[VX_FLUTE] && k) {
                    float low = fm_clampf((1046.5f - hz) / 785.0f, 0, 1);
                    float puff = ld.fch * ld.fch;
                    w = reg * fl_weight[k] * (k == 1 ? 0.08f + 0.14f * low + 0.3f * puff :
                                              k == 2 ? 0.02f + 0.06f * low + 0.1f * puff : 0);
                }
                for (p = 0; p <= k; p++)
                    aim[p] += w * U[k][p];
            }
            for (p = 0; p < 8; p++)                  /* (moved there evenly: in steps they hiss) */
                fl_step[p] = (aim[p] - ld.fq[p]) * (1.0f / 32.0f);
            fl_blow = fl_air * ld.vel * (1.0f / 0.7f);      /* (the noise keeps its place under the tone, soft or loud: measured) */
            ph = fm_minf(hz, 0.45f * VX_SR) * (1.0f / VX_SR);
            ld.frc = fm_sin_turns(ph + 0.25f), ld.frs = fm_sin_turns(ph);
            ph = 1.5f - 0.5f * (ld.fc * ld.fc + ld.fs * ld.fs);   /* (the phasor kept on the unit circle) */
            ld.fc *= ph, ld.fs *= ph;
        }
        ph = ld.fc * ld.frc - ld.fs * ld.frs;               /* the phasor turned: cos and sin of the phase */
        ld.fs = s1 = ld.fs * ld.frc + ld.fc * ld.frs;
        ld.fc = ph;
        for (k = 0; k < 8; k++)
            ld.fq[k] += fl_step[k];
        s = ld.fq[7];
        for (k = 6; k >= 0; k--)
            s = s * ph + ld.fq[k];
        s *= s1;
        n = lrand(&lb.rs);                                 /* (the violin's stream: never both at once) */
        ld.fn1 += fl_dark * (n - ld.fn1);                  /* (two lowpasses near 2 kHz; driven by the noise: no denormal) */
        ld.fn3 += fl_dark * (ld.fn1 - ld.fn3);
        ld.fn2 += 0.085f * (ld.fn3 - ld.fn2);              /* (~600 Hz highpass) */
        n = ld.fn3 - ld.fn2;
        ld.fch = fm_flush(ld.fch * 0.9991f);                      /* (the chiff: ~25 ms) */
        ph = ld.env * ld.brs;
        return ph * s + n * (ph * fl_blow * (0.7f + 0.3f * s1) + fl_chiff * ld.vel * ld.fch);
    }
}

/* ------------------------------------------------------------------ mridangam ---
 * Each stroke: its six strongest modes as decaying phasors over a short click, fitted to real strokes. The right head
 * rings Sa's harmonics 2..5 (C. V. Raman: the loaded membrane's lowest modes are harmonic). Gumki: a sine pressed up,
 * over a thud. */
#define MR_NV 4                 /* three for the right head in turn, the last the left head's */
#define MR_NM 6
typedef struct {
    float re[MR_NM], im[MR_NM], c[MR_NM], s[MR_NM], click, cd, clp, col;   /* c, s: the turn and the decay in one */
    int modes;  /* upper bound on still-ringing modes, reset at each strike */
} mr_voice_t;
static mr_voice_t mr[MR_NV];
static int mr_next;
static struct {
    float ph, hz, hz0, bend, bt, amp, d, thud, td, tlp, tc;
} th;
static float mr_level;

typedef struct { float ratio[MR_NM], amp[MR_NM], t60[MR_NM], click, click_ms, col; } mr_stroke_t;
/* Fitted to the Mridangam Stroke Dataset's isolated strokes (docs/KUTCHERI.md): ratios to tara Sa, levels, T60 (s) */
static const mr_stroke_t MR[8] = {
    {{1.000f, 1.500f, 2.500f, 3.000f, 3.470f, 4.520f}, {0.267f, 0.360f, 1.166f, 0.316f, 0.460f, 1.399f},
     {0.550f, 0.400f, 0.222f, 0.199f, 0.153f, 0.108f}, 14.625f, 15.0f, 0.27f},   /* nam */
    {{1.000f, 3.470f, 1.500f, 4.520f, 0.550f, 2.500f}, {0.237f, 0.374f, 0.708f, 0.743f, 0.608f, 0.550f},
     {1.098f, 0.421f, 0.421f, 0.274f, 0.199f, 0.178f}, 7.465f, 15.0f, 0.17f},   /* dhin */
    {{1.000f, 1.500f, 0.550f, 4.520f, 3.470f, 2.500f}, {0.412f, 0.621f, 0.386f, 0.960f, 0.518f, 1.218f},
     {0.560f, 0.404f, 0.385f, 0.312f, 0.312f, 0.193f}, 12.729f, 15.0f, 0.19f},   /* chapu */
    {{1.000f, 0.375f, 2.000f, 3.470f, 1.500f, 2.500f}, {0.396f, 1.115f, 0.160f, 0.124f, 1.880f, 0.414f},
     {0.789f, 0.536f, 0.397f, 0.316f, 0.266f, 0.185f}, 12.287f, 3.4f, 0.13f},   /* dheem */
    {{1.000f, 1.500f, 0.550f, 3.470f, 2.500f, 4.520f}, {0.076f, 0.126f, 0.064f, 0.064f, 0.197f, 0.139f},
     {0.229f, 0.184f, 0.184f, 0.113f, 0.102f, 0.100f}, 1.165f, 15.0f, 0.24f},   /* ki */
    {{0.375f, 1.000f, 1.500f, 0.550f, 4.520f, 3.000f}, {0.028f, 0.051f, 0.117f, 0.057f, 0.104f, 0.219f},
     {0.371f, 0.258f, 0.173f, 0.110f, 0.109f, 0.096f}, 1.440f, 5.0f, 0.10f},   /* ta */
    {{0.550f, 0.375f, 1.500f, 2.000f, 1.000f, 2.500f}, {0.043f, 0.049f, 0.097f, 0.082f, 0.521f, 0.140f},
     {0.450f, 0.307f, 0.307f, 0.180f, 0.145f, 0.100f}, 4.944f, 15.0f, 0.10f},   /* tha */
    {{1.000f, 0.375f, 2.000f, 1.500f, 0.550f, 2.500f}, {0.243f, 0.786f, 0.116f, 0.559f, 0.941f, 0.375f},
     {0.457f, 0.440f, 0.327f, 0.263f, 0.159f, 0.124f}, 15.271f, 2.0f, 0.10f},   /* thom */
};

static float t60_mul(float t60) { return fm_powf(0.001f, 1.0f / (t60 * VX_SR)); }

/* No two strokes land on the same spot: each mode's level moves a little (measured between equal strokes: 1-2 dB
 * in the low modes, 2-3 dB in the high ones and the click). Its own dice, so no other player's noise moves. */
static uint32_t mr_dice[3];                            /* the mridangam's, the ghatam's, the kanjira's */
static float mr_roll(uint32_t *dice)                              /* -1..1 */
{
    *dice = *dice * 1664525u + 1013904223u;
    return (float)(*dice >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

static float mr_spot(uint32_t *dice, float db)
{
    float a = 0.0f;
    int i;
    for (i = 0; i < 3; i++)
        a += mr_roll(dice);
    return fm_expf(0.1151f * db * a);                   /* (three dice: sd 1) */
}

/* A stroke's turns at this sruti, worked out at its first strike: a strike must not cost a block. */
static struct { float sa, c[MR_NM], s[MR_NM], cd; } mr_tune[8];

static void head(mr_voice_t *v, int k, float vel)
{
    const mr_stroke_t *p = &MR[k];
    int m;
    if (mr_tune[k].sa != sa_hz) {
        mr_tune[k].sa = sa_hz;
        mr_tune[k].cd = t60_mul(p->click_ms * 0.001f);
        for (m = 0; m < MR_NM; m++) {
            float w = FM_TWO_PI * 2.0f * sa_hz * p->ratio[m] / VX_SR, d = t60_mul(p->t60[m]);
            mr_tune[k].c[m] = d * fm_cosf(w);
            mr_tune[k].s[m] = d * fm_sinf(w);
        }
    }
    v->modes = MR_NM;
    for (m = 0; m < MR_NM; m++) {
        v->im[m] = p->amp[m] * vel * mr_spot(&mr_dice[0], p->ratio[m] < 1.8f ? 1.3f : 2.2f);
        if (m & 1) v->im[m] = -v->im[m];
        v->re[m] = 0.0f;                                /* (a struck skin starts from rest) */
        v->c[m] = mr_tune[k].c[m];
        v->s[m] = mr_tune[k].s[m];
    }
    v->click = p->click * vel * mr_spot(&mr_dice[0], 2.2f);
    v->cd = mr_tune[k].cd;
    v->col = p->col;
    v->clp = 0.0f;
}

static void right_head(int k, float vel)
{
    head(&mr[mr_next], k, vel);
    mr_next = (mr_next + 1) % (MR_NV - 1);
}

static void left_head(int k, float vel)
{
    if (k != VX_MR_GUMKI) {
        head(&mr[MR_NV - 1], k == VX_MR_THA ? 6 : 7, vel);
        th.d = t60_mul(0.03f);                          /* (the hand stops a gumki still sounding) */
        return;
    }
    th.hz0 = 0.75f * sa_hz;                             /* the thoppi sits near mandra Pa */
    th.hz = th.hz0;
    th.bend = k == VX_MR_GUMKI ? 0.4f : k == VX_MR_THOM ? -0.03f : 0.0f;
    th.bt = 0.0f;
    th.amp = (k == VX_MR_THA ? 0.5f : 1.0f) * vel;
    th.d = t60_mul(k == VX_MR_THA ? 0.12f : k == VX_MR_GUMKI ? 0.7f : 0.6f);
    th.thud = (k == VX_MR_THA ? 3.0f : 0.5f) * vel;    /* tha: a dry slap, its thud bright and up front */
    th.tc = k == VX_MR_THA ? 0.3f : 0.08f;
    th.td = t60_mul(0.012f);
}

/* ------------------------------------------------------------------ ghatam, kanjira ---
 * GHATAM   a clay pot. Its shell: six modes measured on ghatams in concert (docs/GHATAM.md), the lowest near
 *          760 Hz and the clay's ring at 1.6-2.7 kHz, struck near the neck (nam) or clipped by the fingertips (ki). Its mouth: the air in
 *          the pot is a Helmholtz resonator near madhya Sa (gumki: the open palm on the mouth), its radiation damping
 *          heavy; the player closes the mouth on the belly and the pitch sinks.
 * KANJIRA  a frame drum. Its lizard skin is a membrane: modes on the ratios of the Bessel zeros j_mn / j_01 from
 *          madhya Pa (Sa x 3/2), which the left hand bends upward by pressing the skin (bend). One pair of coin
 *          jingles in the frame rattles with every stroke: a few clicks a few ms apart, ringing high.
 * Modes are phasors (a rotation a sample, as the mridangam's: no sine per sample), so a stroke's pitch can bend:
 * f x (1 + bend (1 - e^-t/tau)), the rotation retuned every UP_BEND samples while it bends. */
#define UP_BEND 16
#define UP_NM 6
typedef struct {
    float re[UP_NM], im[UP_NM], c[UP_NM], s[UP_NM];     /* the phasor (cos, sin of the phase), its rotation */
    float hz[UP_NM], amp[UP_NM], d[UP_NM];               /* cycles a sample (unbent), level, decay a sample */
    float bend, bt, btau, e, ed, click, cd, clp, cc;     /* e: the voice's level bound, falling by ed */
    int lean;                                            /* the tavil's (six at once): at half the rate (its modes end
                                                          * at 3.3 kHz), the bend held once done, at rest from -80 dB */
    int modes;
    float *ahead;                                        /* this block's modes, already summed (up_run), or 0 */
} up_voice_t;
typedef struct { float amp[UP_NM], t60[UP_NM], click, click_ms, cc, bend, bend_ms; } up_stroke_t;
static const float GH_R[UP_NM] = {1.0f, 2.18f, 2.71f, 2.87f, 3.24f, 3.45f};
static const float KJ_R[UP_NM] = {1.0f, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f};
static const up_stroke_t UP[VX_ST_N - VX_MR_N] = {
    /* ghatam: nam, ki (shell); gumki (the air: one mode, a faint octave from the mouth's nonlinearity) */
    {{1.00f, 0.85f, 0.26f, 0.12f, 0.12f, 0.20f}, {0.28f, 0.26f, 0.19f, 0.17f, 0.16f, 0.24f}, 0.40f, 1.5f, 0.5f, 0, 1},
    {{0.18f, 0.40f, 0.22f, 0.20f, 0.42f, 0.60f}, {0.05f, 0.08f, 0.06f, 0.06f, 0.07f, 0.09f}, 0.60f, 1.2f, 0.6f, 0, 1},
    {{1.00f, 0.04f, 0, 0, 0, 0}, {0.52f, 0.12f, 0.01f, 0.01f, 0.01f, 0.01f}, 0.60f, 6.0f, 0.05f, -0.08f, 30.0f},
    {{0}, {0}, 0, 1, 0, 0, 1},                           /* (dhom: gumki and nam together) */
    /* kanjira: bass, bend, nam, ki */
    {{1.00f, 0.40f, 0.25f, 0.18f, 0.10f, 0.07f}, {0.45f, 0.30f, 0.20f, 0.18f, 0.14f, 0.12f}, 0.30f, 2.0f, 0.3f, 0, 1},
    {{1.00f, 0.40f, 0.25f, 0.18f, 0.10f, 0.07f}, {0.45f, 0.30f, 0.20f, 0.18f, 0.14f, 0.12f}, 0.30f, 2.0f, 0.3f, 0.35f,
     45.0f},
    {{0.35f, 0.60f, 0.55f, 0.50f, 0.40f, 0.35f}, {0.09f, 0.08f, 0.07f, 0.06f, 0.05f, 0.05f}, 0.70f, 1.5f, 0.6f, 0, 1},
    {{0.20f, 0.30f, 0.30f, 0.25f, 0.20f, 0.20f}, {0.04f, 0.04f, 0.035f, 0.03f, 0.03f, 0.03f}, 0.50f, 1.0f, 0.6f, 0, 1},
};
static const float JINGLE[4] = {0.6f, 0.6f, 1.0f, 0.8f};   /* the jingles' share: bass, bend, nam, ki */
static up_voice_t gh[2], kj[2], gm;      /* ghatam shell, kanjira skin (two each, in turn), the ghatam's air */
static int gh_next, kj_next;
static struct {
    int n, at[3];                         /* samples since the stroke; the clicks' times */
    float a[3], env, bl, bb, rre[2], rim[2], rc[2], rs[2], rd;
} jg;

static void up_strike(up_voice_t *v, const up_stroke_t *p, const float *ratio, float f0, float vel)
{
    int m;
    float dmax = 0.0f;
    v->modes = UP_NM;
    v->e = 0.0f;
    for (m = 0; m < UP_NM; m++) {
        v->hz[m] = fm_minf(f0 * ratio[m], 0.45f * VX_SR) * (1.0f / VX_SR);
        v->amp[m] = p->amp[m] * vel;
        v->d[m] = t60_mul(p->t60[m]);
        v->re[m] = 1.0f;
        v->im[m] = 0.0f;
        v->c[m] = fm_sin_turns(v->hz[m] + 0.25f);
        v->s[m] = fm_sin_turns(v->hz[m]);
        v->e += v->amp[m];
        dmax = fm_maxf(dmax, v->d[m]);
    }
    v->ed = dmax;
    v->bend = p->bend;
    v->bt = 0.0f;
    v->btau = 1.0f / (p->bend_ms * 0.001f * VX_SR);
    v->click = p->click * vel;
    v->cd = t60_mul(p->click_ms * 0.001f);
    v->cc = p->cc;
    v->clp = 0.0f;
    v->lean = 0;
}

static int up_quiet(const up_voice_t *v)
{
    return v->e < (v->lean ? 1e-4f : 1e-5f) && v->click < 1e-6f && fm_fabsf(v->clp) < 1e-6f;
}

/* The block's n samples of the modes, mode by mode with its state in registers (up_tick adds the click, whose noise is
 * drawn sample by sample with the other players'). Not for the tavils and talams: lean, at half the rate. */
static void up_run(up_voice_t *v, float *out, int n)
{
    int at, m, i, to;
    v->ahead = up_quiet(v) ? 0 : out;
    if (!v->ahead)
        return;
    for (i = 0; i < n; i++)
        out[i] = 0.0f;
    for (at = 0; at < n; at = to) {
        to = n;
        if (v->bend != 0.0f) {            /* (bending: the rotation retuned now and then) */
            int past = (int)v->bt % UP_BEND;
            if (!past) {
                float k = 1.0f + v->bend * (1.0f - fm_expf(-(v->bt + 0.5f * UP_BEND) * v->btau));
                for (m = 0; m < v->modes; m++) {
                    v->c[m] = fm_sin_turns(v->hz[m] * k + 0.25f);
                    v->s[m] = fm_sin_turns(v->hz[m] * k);
                }
            }
            if (to > at + UP_BEND - past)
                to = at + UP_BEND - past;
            v->bt += (float)(to - at);
        }
        for (m = 0; m < v->modes; m++) {
            float re = v->re[m], im = v->im[m], amp = v->amp[m];
            const float c = v->c[m], s = v->s[m], d = v->d[m];
            for (i = at; i < to && amp >= 1e-4f; i++) {
                float t = re * c - im * s;
                im = re * s + im * c;
                re = t;
                out[i] += amp * im;
                amp *= d;                 /* (no flush: amp >= 1e-4 here, d >= 0.98 (t60 >= 0.01 s), never near a denormal) */
            }
            v->re[m] = re, v->im[m] = im;
            v->amp[m] = amp < 1e-4f ? 0.0f : amp;   /* (died away, -80 dB under a full stroke: nothing to turn) */
        }
        while (v->modes && v->amp[v->modes - 1] == 0.0f)
            v->modes--;
    }
}

static float up_tick(up_voice_t *v)
{
    float y = 0.0f, k = 1.0f;
    int m;
    if (up_quiet(v))
        return 0.0f;
    if (v->ahead) {
        y = *v->ahead++;
        goto click;
    }
    if (v->lean && v->bend != 0.0f && v->bt * v->btau > 7.0f) {   /* (the bend done, within 0.1 %: tuned to its end, held) */
        for (m = 0; m < v->modes; m++) {
            v->c[m] = fm_sin_turns(v->hz[m] * (1.0f + v->bend) + 0.25f);
            v->s[m] = fm_sin_turns(v->hz[m] * (1.0f + v->bend));
        }
        v->bend = 0.0f;
    }
    if (v->bend != 0.0f) {                /* (bending: the rotation retuned now and then) */
        if (!((int)v->bt % UP_BEND)) {
            k += v->bend * (1.0f - fm_expf(-(v->bt + 0.5f * UP_BEND) * v->btau));
            for (m = 0; m < v->modes; m++) {
                v->c[m] = fm_sin_turns(v->hz[m] * k + 0.25f);
                v->s[m] = fm_sin_turns(v->hz[m] * k);
            }
        }
        v->bt += 1.0f;
    }
    for (m = 0; m < v->modes; m++) {
        float re, im;
        if (v->amp[m] < 1e-4f) {          /* (a mode died away, -80 dB under a full stroke: nothing to turn) */
            v->amp[m] = 0.0f;
            if (m+1 == v->modes) v->modes--;
            continue;
        }
        re = v->re[m] * v->c[m] - v->im[m] * v->s[m];
        im = v->re[m] * v->s[m] + v->im[m] * v->c[m];
        v->re[m] = re;
        v->im[m] = im;
        y += v->amp[m] * im;
        v->amp[m] *= v->d[m];             /* (no flush: amp >= 1e-4 here, d >= 0.98 (t60 >= 0.01 s), never near a denormal) */
    }
click:
    v->e = fm_flush(v->e * v->ed);
    v->clp += v->cc * (frand() * v->click - v->clp);
    v->clp = fm_flush(v->clp);
    v->click = fm_flush(v->click * v->cd);
    return y + v->clp;
}

static void jingle(float a)               /* the coins: three clicks, 0, ~7 and ~15 ms, each softer */
{
    jg.n = 0;
    jg.at[0] = 0;
    jg.at[1] = 280 + (int)(40.0f * frand());
    jg.at[2] = 640 + (int)(60.0f * frand());
    jg.a[0] = a;
    jg.a[1] = 0.6f * a;
    jg.a[2] = 0.35f * a;
}

static float jingles(void)
{
    float y = 0.0f, x;
    int i;
    for (i = 0; i < 3; i++)
        if (jg.n == jg.at[i] && jg.a[i] > 0.0f) {
            jg.env += jg.a[i];
            jg.rre[0] += 0.5f * jg.a[i];
            jg.rre[1] += 0.35f * jg.a[i];
            jg.a[i] = 0.0f;
        }
    if (jg.n < 4096)
        jg.n++;
    if (jg.env < 1e-6f && fm_fabsf(jg.rre[0]) + fm_fabsf(jg.rim[0]) + fm_fabsf(jg.rre[1]) + fm_fabsf(jg.rim[1]) < 1e-6f)
        return 0.0f;
    x = frand() * jg.env;                 /* metal: noise through a band near 6.5 kHz (state variable), and two rings */
    jg.bl += 0.8f * jg.bb;
    jg.bb += 0.8f * (x - jg.bl - 0.35f * jg.bb);
    jg.bl = fm_flush(jg.bl);
    jg.bb = fm_flush(jg.bb);
    y += jg.bb;
    jg.env = fm_flush(jg.env * 0.9925f);  /* (a click: ~3 ms) */
    for (i = 0; i < 2; i++) {
        float re = jg.rre[i] * jg.rc[i] - jg.rim[i] * jg.rs[i], im = jg.rre[i] * jg.rs[i] + jg.rim[i] * jg.rc[i];
        jg.rre[i] = fm_flush(re * jg.rd);
        jg.rim[i] = fm_flush(im * jg.rd);
        y += jg.rre[i];
    }
    return y;
}

/* Each stroke on its own spot, by the spread measured between the mridangam's equal strokes (no single strokes of these
 * two were found to measure: docs/HAND.md) */
static void upa_spot(up_voice_t *v, uint32_t *dice)
{
    int m;
    v->e = 0.0f;
    for (m = 0; m < UP_NM; m++) {
        v->amp[m] *= mr_spot(dice, m < 2 ? 1.3f : 2.2f);
        v->e += v->amp[m];
    }
    if (dice == &mr_dice[1])                            /* (the kanjira's click stays: its coins speak over it) */
        v->click *= mr_spot(dice, 2.2f);
}

#include "morsing.h"

/* a pot is chosen to suit the sruti: its shell's lowest mode a Pa, Ga or Sa of the drone, always 770-1000 Hz */
static float gh_shell(void) { return sa_hz < 165.0f ? 6.0f : sa_hz < 200.0f ? 5.0f : 4.0f; }

static void upa_stroke(int k, float vel)
{
    const up_stroke_t *p = &UP[k - VX_MR_N];
    switch (k) {
    case VX_GH_NAM: case VX_GH_KI:
        up_strike(&gh[gh_next], p, GH_R, gh_shell() * sa_hz, vel);
        upa_spot(&gh[gh_next], &mr_dice[1]);
        gh_next ^= 1;
        break;
    case VX_GH_GUMKI:
        up_strike(&gm, p, GH_R, sa_hz, vel);
        upa_spot(&gm, &mr_dice[1]);
        break;
    case VX_GH_DHOM:
        upa_stroke(VX_GH_GUMKI, vel);
        upa_stroke(VX_GH_NAM, 0.7f * vel);
        break;
    default:                              /* the kanjira */
        if (morsing.enabled) { morsing_stroke(k,vel); break; }
        up_strike(&kj[kj_next], p, KJ_R, 1.5f * sa_hz, vel);
        upa_spot(&kj[kj_next], &mr_dice[2]);
        kj_next ^= 1;
        jingle(JINGLE[k - VX_KJ_BASS] * vel);
        break;
    }
}

static float ghatam(void)
{
    float s = up_tick(&gh[0]) + up_tick(&gh[1]) + up_tick(&gm);
    return s != 0.0f ? fm_tanhf(s * 0.3f) : 0.0f;   /* (silent: no tanh to take) */
}
static float kanjira(void)
{
    if (morsing.enabled) return morsing_tick();
    float s = up_tick(&kj[0]) + up_tick(&kj[1]) + jingles();
    return s != 0.0f ? fm_tanhf(s * 0.3f) : 0.0f;
}

static void upa_init(void)
{
    static const up_voice_t quiet;
    int i;
    gh[0] = gh[1] = kj[0] = kj[1] = gm = quiet;
    gh_next = kj_next = 0;
    morsing_init();
    jg.n = 4096;
    jg.env = jg.bl = jg.bb = 0.0f;
    for (i = 0; i < 3; i++)
        jg.at[i] = 0, jg.a[i] = 0.0f;
    for (i = 0; i < 2; i++) {
        float w = FM_TWO_PI * (i ? 7900.0f : 5300.0f) / VX_SR;
        jg.rre[i] = jg.rim[i] = 0.0f;
        jg.rc[i] = fm_cosf(w);
        jg.rs[i] = fm_sinf(w);
    }
    jg.rd = t60_mul(0.07f);
}

static float upa_sum(void)                /* (vx_ok: every state the two drums keep) */
{
    float s = jg.env + jg.bl + jg.bb + jg.rre[0] + jg.rim[0] + jg.rre[1] + jg.rim[1];
    int m;
    for (m = 0; m < UP_NM; m++)
        s += gh[0].amp[m] + gh[1].amp[m] + kj[0].amp[m] + kj[1].amp[m] + gm.amp[m] + gm.re[m] + gm.im[m] + kj[0].re[m] +
             kj[0].im[m] + kj[1].re[m] + kj[1].im[m];
    return s + gh[0].clp + gh[1].clp + kj[0].clp + kj[1].clp + gm.clp;
}

/* ------------------------------------------------------------------ periya melam ---
 * The tavil (docs/NADASWARAM_RESEARCH.md, measured on a tavil solo). The toppi, struck with a stick: modes at 135, 183,
 * 210, 248 Hz and the valandalai ringing with it at 522; a hard stroke starts sharp (about 165 Hz) and sinks as the
 * skin settles (to about 120 Hz in 50-120 ms); T60 about 0.5 s. The valandalai, the hand in thimbles: a strong mode at
 * 533 Hz and 611, 649, 684, 724, 781 above it, T60 0.15-0.53 s; a thimble's crack. Neither head is tuned to the sruti.
 * The talam: small thick bronze cymbals, inharmonic modes (1.85-6.8 kHz: lines rising out of a recital where it
 * plays), ringing about a second open, a short clash closed; never tuned. */
static const float TV_TR[UP_NM] = {1.0f, 1.356f, 1.556f, 1.837f, 3.867f, 1.0f};
static const float TV_VR[UP_NM] = {1.0f, 1.146f, 1.218f, 1.283f, 1.358f, 1.465f};
/* the valandalai's upper modes: 1001 and 1265 Hz (measured) and the membrane's on up to 3.3 kHz, short-lived; the
 * solo's strokes keep 2-4 kHz only 8 dB under 0.5-2 kHz */
static const float TV_VH[UP_NM] = {1.878f, 2.373f, 3.02f, 4.45f, 5.30f, 6.15f};
static const up_stroke_t TV_HI = {{0.70f, 0.60f, 0.55f, 1.00f, 0.90f, 0.80f}, {0.12f, 0.10f, 0.08f, 0.07f, 0.06f, 0.05f},
                                  0, 1, 0, 0, 1};
static const float TV_HIV[3] = {0.8f, 1.0f, 0.6f};      /* their share: din, ta, ki */
static const float TL_R[UP_NM] = {1.0f, 1.977f, 2.255f, 2.755f, 3.325f, 3.686f};
static const up_stroke_t TV[VX_ST_N - VX_TV_TOM] = {
    /* toppi: tom (open), dhi (the stick stays on the skin) */
    {{1.00f, 0.45f, 0.35f, 0.25f, 0.12f, 0}, {0.55f, 0.42f, 0.35f, 0.30f, 0.25f, 0.01f}, 0.55f, 4.0f, 0.70f, -0.28f, 40.0f},
    {{0.80f, 0.35f, 0.25f, 0.15f, 0.05f, 0}, {0.09f, 0.07f, 0.06f, 0.05f, 0.05f, 0.01f}, 0.65f, 3.0f, 0.75f, -0.12f, 25.0f},
    /* valandalai: din (open), ta (a thimble, damped), ki (fingertips) */
    {{1.00f, 0.60f, 0.50f, 0.45f, 0.40f, 0.35f}, {0.53f, 0.30f, 0.25f, 0.20f, 0.18f, 0.15f}, 1.20f, 10.0f, 0.85f, 0, 1},
    {{0.70f, 0.50f, 0.45f, 0.40f, 0.35f, 0.30f}, {0.06f, 0.05f, 0.05f, 0.045f, 0.04f, 0.04f}, 1.00f, 2.5f, 0.90f, 0, 1},
    {{0.40f, 0.30f, 0.28f, 0.25f, 0.22f, 0.20f}, {0.05f, 0.045f, 0.04f, 0.04f, 0.035f, 0.035f}, 0.50f, 1.5f, 0.80f, 0, 1},
    /* talam: open, closed */
    {{0.50f, 0.60f, 0.55f, 0.45f, 0.40f, 0.30f}, {1.2f, 0.9f, 0.8f, 0.7f, 0.6f, 0.5f}, 0.50f, 3.0f, 0.95f, 0, 1},
    {{0.40f, 0.50f, 0.45f, 0.40f, 0.35f, 0.30f}, {0.08f, 0.07f, 0.07f, 0.06f, 0.06f, 0.05f}, 0.60f, 2.0f, 0.95f, 0, 1},
};
#define TV_TOPPI_HZ 165.0f
#define TV_VALAN_HZ 533.0f
#define TL_HZ 1852.0f
static up_voice_t tv[2][3], tl[2];       /* [tavil][toppi, valandalai, its upper modes]: the first and the second
                                          * tavil; the talam */
static int tl_next;

static void up_half(up_voice_t *v)       /* a struck voice ticked every other sample: the same sound */
{
    int m;
    for (m = 0; m < UP_NM; m++) {
        v->hz[m] *= 2.0f;
        v->d[m] *= v->d[m];
        v->c[m] = fm_sin_turns(v->hz[m] + 0.25f);
        v->s[m] = fm_sin_turns(v->hz[m]);
    }
    v->ed *= v->ed;
    v->cd *= v->cd;
    v->btau *= 2.0f;
    v->cc = 1.0f - (1.0f - v->cc) * (1.0f - v->cc);
    v->lean = 1;
}
static void tavil(int which, int k, float vel)
{
    const up_stroke_t *p = &TV[k - VX_TV_TOM];
    if (k == VX_TV_TOM || k == VX_TV_DHI) {
        up_strike(&tv[which][0], p, TV_TR, TV_TOPPI_HZ * (1.0f + 0.04f * vel), vel);   /* (harder: sharper) */
        up_half(&tv[which][0]);
    } else {
        up_strike(&tv[which][1], p, TV_VR, TV_VALAN_HZ, vel);
        up_strike(&tv[which][2], &TV_HI, TV_VH, TV_VALAN_HZ, vel * TV_HIV[k - VX_TV_DIN]);
        up_half(&tv[which][1]);
        up_half(&tv[which][2]);
    }
}

/* a mridangam's (or, on the second tavil, the ghatam's or the kanjira's) stroke on the tavil: the bass on the toppi,
 * the rest on the valandalai, open or damped as it was */
static int on_tavil(int k)
{
    switch (k) {
    case VX_MR_THOM: case VX_MR_GUMKI: case VX_GH_GUMKI: case VX_KJ_BASS: case VX_KJ_BEND: return VX_TV_TOM;
    case VX_MR_THA: return VX_TV_DHI;
    case VX_MR_NAM: case VX_MR_DHIN: case VX_MR_CHAPU: case VX_MR_DHEEM: case VX_GH_NAM: case VX_KJ_NAM: return VX_TV_DIN;
    case VX_MR_TA: return VX_TV_TA;
    default: return VX_TV_KI;                           /* ki: the mridangam's, the ghatam's, the kanjira's */
    }
}

static void temple_stroke(int k, float vel)
{
    int second = k >= VX_GH_NAM && k <= VX_KJ_KI;
    float v = second ? 0.6f * vel : vel;
    if (k >= VX_TV_TOM && k <= VX_TV_KI) {
        tavil(0, k, vel);
        return;
    }
    if (k == VX_TL_OPEN || k == VX_TL_CLOSED) {
        up_strike(&tl[tl_next], &TV[k - VX_TV_TOM], TL_R, TL_HZ, vel);
        tl_next ^= 1;
        return;
    }
    if (k == VX_MR_THAM || k == VX_MR_DHOM || k == VX_GH_DHOM) {   /* both heads */
        tavil(second, VX_TV_TOM, v);
        tavil(second, VX_TV_DIN, 0.8f * v);
        return;
    }
    tavil(second, on_tavil(k), v);
}

static float tv_was, tv_now;              /* the tavils at half the rate: the last two, interpolated between */
static int tv_odd;
static float tavils(void)
{
    float s = now.player[1]*(up_tick(&tv[0][0]) + up_tick(&tv[0][1]) + up_tick(&tv[0][2])) +
              0.8f * now.player[2] * (up_tick(&tv[1][0]) + up_tick(&tv[1][1]) + up_tick(&tv[1][2]));
    return s != 0.0f ? fm_tanhf(s * 0.26f) : 0.0f;
}
static float talam(void)
{
    float s = up_tick(&tl[0]) + up_tick(&tl[1]);
    return s != 0.0f ? fm_tanhf(s * 0.12f) : 0.0f;
}

void vx_temple(int on)
{
    if (on && !temple)
        temple_t = 0;
    tp_rest &= on != 0;
    temple = on != 0;
    if (!temple)
        vx_ottu(0);
}
void vx_ottu(int on) { ot.fast = temple && on ? 1.0f : 0.0f; }   /* (ot.fast: blowing) */

/* the ottu: its own breath (circular breathing: never a gap), swelling in over 0.4 s; let go, it stops in 0.5 s */
static float ottu(void)
{
    if (ot.fast < 0.5f && ot_env < 1e-5f) {
        ot_env = 0.0f;
        return 0.0f;
    }
    ot_env += ((ot.fast > 0.5f ? 1.0f : 0.0f) - ot_env) * (ot.fast > 0.5f ? 1.0f / (0.4f * VX_SR) : 1.0f / (0.08f * VX_SR));
    ot_env = fm_flush(ot_env);
    if (++ot.n >= 32) {
        ot.n = 0;
        ot.wob = fm_flush(ot.wob + 0.01f * (0.04f * frand() - ot.wob));
        ot.shim = fm_flush(ot.shim + 0.01f * (0.8f * frand() - ot.shim));
    }
    return reed(&ot, 2.0f * sa_hz * (1.0f + ot.wob), ot_env, 1.0f) * 0.03f * (1.0f + ot.shim);
}

static void temple_init(void)
{
    static const up_voice_t quiet;
    tv[0][0] = tv[0][1] = tv[0][2] = tv[1][0] = tv[1][1] = tv[1][2] = tl[0] = tl[1] = quiet;
    tv_was = tv_now = 0.0f;
    tv_odd = 0;
    tl_next = 0;
}

static float temple_sum(void)
{
    float s = 0.0f;
    int h, md;
    for (h = 0; h < 2; h++)               /* (the two tavils, the two talam plates) */
        for (md = 0; md < UP_NM; md++)
            s += tv[h][0].amp[md] + tv[h][0].im[md] + tv[h][1].amp[md] + tv[h][1].im[md] + tv[h][2].amp[md] +
                 tv[h][2].im[md] + tl[h].amp[md] + tl[h].im[md];
    return s + tv_was + tv_now + tv[0][0].clp + tv[0][1].clp + tv[0][2].clp + tv[1][0].clp + tv[1][1].clp + tv[1][2].clp + tl[0].clp +
           tl[1].clp;
}

void vx_stroke(int k, float vel)
{
    if (!(vel > 0.0f))                                  /* (NaN too) */
        return;
    vel = fm_minf(vel, 1.0f);
    if (temple || k >= VX_TV_TOM) {
        if (k >= 0 && k < VX_ST_N)
            temple_stroke(k, vel);
        return;
    }
    switch (k) {
    case VX_MR_THA: case VX_MR_THOM: case VX_MR_GUMKI: left_head(k, vel); break;
    case VX_MR_THAM: left_head(VX_MR_THOM, vel); right_head(VX_MR_NAM, vel); break;
    case VX_MR_DHOM: left_head(VX_MR_THOM, vel); right_head(VX_MR_DHEEM, vel); break;
    default:
        if (k >= 0 && k <= VX_MR_TA)
            right_head(k, vel);
        else if (k >= VX_MR_N && k < VX_ST_N)
            upa_stroke(k, vel);
        break;
    }
}

/* The block's n samples of every ringing mode, each in one run with its state in registers. Kept apart, not summed:
 * mridangam() adds them in the order it always has, between the clicks' noise. */
static float mr_out[MR_NV * MR_NM][VX_BLOCK];
static int mr_ring[MR_NV];                /* the modes of each voice in mr_out this block */

static void mr_run(int n)
{
    int i, m, k;
    for (i = 0; i < MR_NV; i++) {
        mr_voice_t *v = &mr[i];
        mr_ring[i] = v->modes;
        for (m = 0; m < v->modes; m++) {
            float re = v->re[m], im = v->im[m], *out = mr_out[i * MR_NM + m];
            const float c = v->c[m], s = v->s[m];
            for (k = 0; k < n && !(fm_fabsf(re) + fm_fabsf(im) < 1e-4f); k++) {   /* (over it: never a denormal) */
                float t = re * c - im * s;
                im = re * s + im * c;
                re = t;
                out[k] = re;
            }
            if (k < n)                    /* (died away, -80 dB: nothing to turn) */
                re = im = 0.0f;
            for (; k < n; k++)
                out[k] = 0.0f;
            v->re[m] = re, v->im[m] = im;
        }
        while (v->modes && v->re[v->modes - 1] == 0.0f && v->im[v->modes - 1] == 0.0f)
            v->modes--;
    }
}

static float mridangam(int k)             /* the block's sample k */
{
    float y = 0.0f;
    int i, m;
    for (i = 0; i < MR_NV; i++) {
        mr_voice_t *v = &mr[i];
        for (m = 0; m < mr_ring[i]; m++)
            y += mr_out[i * MR_NM + m][k];
        v->clp += v->col * (frand() * v->click - v->clp);
        v->click = fm_flush(v->click * v->cd);
        y += v->clp;
    }
    if (th.amp > 1e-6f || th.thud > 1e-6f) {
        float b = th.bend * (1.0f - fm_expf(-th.bt * (1.0f / (0.05f * VX_SR))));
        th.bt += 1.0f;
        th.hz = th.hz0 * (1.0f + b);
        th.ph += th.hz / VX_SR;
        if (th.ph >= 1.0f)
            th.ph -= 1.0f;
        y += th.amp * (fm_sin_turns(th.ph) + 0.2f * fm_sin_turns(2.0f * th.ph));
        th.amp = fm_flush(th.amp * th.d);
        th.tlp += th.tc * (frand() * th.thud - th.tlp);
        th.thud = fm_flush(th.thud * th.td);
        y += th.tlp * 2.0f;
    }
    mr_level += (fm_fabsf(y) - mr_level) * 0.01f;
    return fm_tanhf(y * 0.28f);                         /* a bus limiter: many strokes at once stay below full scale */
}

/* ------------------------------------------------------------------ hall ---
 * Four delays (prime lengths, ~23..41 ms), a Householder mix, a one-pole damping in each line: about 2 s. */
#define FDN_N 4
#define FDN_LEN 2048
static float fdn_mem[FDN_N][FDN_LEN] VX_POOL;
static const int FDN_D[FDN_N] = {1031, 1327, 1523, 1801};
static int fdn_w;
static float fdn_lp[FDN_N];

static inline void hall(float in, float *ol, float *or_, int stride)
{
    float y[FDN_N], sum = 0.0f;
    int i;
#ifdef __clang__
#pragma clang loop unroll(full)
#endif
    for (i = 0; i < FDN_N; i++) {
        int r = (fdn_w - FDN_D[i]) & (FDN_LEN-1);
        y[i] = fdn_mem[i][r];
        sum += y[i];
    }
    sum *= 0.5f;                          /* Householder: y - 2/N * sum */
#ifdef __clang__
#pragma clang loop unroll(full)
#endif
    for (i = 0; i < FDN_N; i++) {
        float v = (y[i] - sum) * room.feedback;
        fdn_lp[i] = fm_flush(fdn_lp[i] + room.damping * (v - fdn_lp[i]));
        float out = fdn_lp[i] + in;
        fdn_mem[i][fdn_w] = out;
        if (stride == 4) {
            /* Keep the full ring current for a seamless return to bypass. */
            fdn_mem[i][(fdn_w+1)&(FDN_LEN-1)] = out;
            fdn_mem[i][(fdn_w+2)&(FDN_LEN-1)] = out;
            fdn_mem[i][(fdn_w+3)&(FDN_LEN-1)] = out;
        }
    }
    fdn_w = (fdn_w+stride) & (FDN_LEN-1);
    *ol = y[0] + y[2];
    *or_ = y[1] + y[3];
}

/* ------------------------------------------------------------------ mix --- */
static float dc_xl, dc_yl, dc_xr, dc_yr;

#include "practice_audio.h"
void vx_init(void)
{
    linked=0;
    levels_on=0;
    practice_reset();
    static const float neutral[4] = {0};
    int s, i;
    for (int j=0;j<=VX_FX;j++) vx_scene(j,0,neutral);
    now=room;                                           /* (no glide from the last run's) */
    for (int j=VX_MANDOLIN;j<VX_KEYS;j++) recital_tone(j,0,neutral);
    solo = (solo_t){0};
    fx = (effect_t){0};
    dress[0] = dress[1] = (dress_t){0};
    for (int j=0;j<7;j++) {
        sympathetic_bank[j]=(bq_t){0};
        vx_resonance(j,sa_hz*fm_exp2f((float)j/7));
    }
    ais = (ais_t){0};
    bq_bandpass(&ais.air, 290, 0.8f);
    bq_bandpass(&ais.bridge, 2800, 1.1f);
    bq_bandpass(&ais.nose, 1150, 0.7f);
    bq_bandpass(&ais.cone, 620, 1.4f);
    bq_bandpass(&ais.top, 1900, 1.6f);
    swara_init();
    bowls_reset();
    piano_reset();
    synth_reset();
    for (int j=VX_KEYS;j<=VX_FUSION;j++) family_tone(j,0,neutral);
    family_tone(VX_SYNTH,0,neutral);
    vx_tone(VX_VIOLIN, 0, neutral);
    bq_bandpass(&vn_mid, 1350.0f, 2.35f);
    vx_tone(VX_FLUTE, 0, neutral);
    rng = 0x9E3779B9u;                                  /* (deterministic: the same calls render the same audio) */
    for (s = 0; s < VX_NSTRING; s++) {
        for (i = 0; i < KS_LEN; i++)
            ks_mem[s][i] = 0.0f;
        tp[s] = (ks_t){0};
        tp[s].buf = ks_mem[s];
        ks_tune(&tp[s], sa_hz * tp_ratio(s), 0.55f, 7.0f);
    }
    for (s = 0; s < FDN_N; s++) {
        for (i = 0; i < FDN_LEN; i++)
            fdn_mem[s][i] = 0.0f;
        fdn_lp[s] = 0.0f;
    }
    fdn_w = 0;
    dc_xl = dc_yl = dc_xr = dc_yr = 0.0f;
    for (s = 0; s < MR_NV; s++) {
        static const mr_voice_t quiet;
        mr[s] = quiet;
    }
    mr_next = 0;
    mr_dice[0] = mr_dice[1] = mr_dice[2] = 0;
    hand.rs = 338442u;                              /* (its first note is a plain one) */
    hand.push = hand.spot = vn_light = 0.0f;
    upa_init();
    temple_init();
    temple = tp_rest = 0;
    temple_t = 0;
    th.ph = th.amp = th.thud = th.tlp = th.bend = th.bt = 0.0f;
    th.hz0 = th.hz = 0.75f * sa_hz;
    th.d = th.td = th.tc = 0.0f;
    mr_level = 0.0f;
    lb.neck.buf = ab.neck.buf = ld_mem[0], lb.bridge.buf = ab.bridge.buf = ld_mem[1];
    lb.neck.w = lb.bridge.w = ab.neck.w = ab.bridge.w = 0;
    ac.on = 0, ac.env = ac.vel = 0.0f;
    bw_quiet(&lb), bw_quiet(&ab);
    lb.rs = 0x2545F491u, ab.rs = 0x9E3779B9u;
    ld.fs = ld.frc = ld.frs = ld.fn1 = ld.fn2 = ld.fn3 = ld.fch = fl_bloom = 0.0f;
    fl_rest = 0;
    for (i = 0; i < 8; i++)
        ld.fq[i] = fl_step[i] = 0.0f;
    ld.fc = 1.0f;
    ld.fcnt = 0;
    ac.hz = ac.target = ac.prev = sa_hz;
    bq_bandpass(&ab.hill, 2800.0f, 1.2f);
    vn = (ks_t){0};
    vn.buf = vn_mem;
    ld.voice = -1;
    vx_lead(VX_VEENA);
    ld.hz = ld.target = ld.prev = sa_hz;
    ld.vel = 0.0f;
    ld.br = ld.brs = 1.0f;
    vx_tone(VX_VEENA, 0, neutral);
    veena_tune(sa_hz);
    bq_bandpass(&lb.hill, 2800.0f, 1.2f);
    bq_bandpass(&live.body[0], 280.0f, 9.0f);
    bq_bandpass(&live.body[1], 460.0f, 11.0f);
    bq_bandpass(&live.body[2], 555.0f, 12.0f);
    live.rs = 0x2545F491u;
    gs_h = (ks_t){0};
    gs_v = (ks_t){0};
    gs_h.buf = ld_mem[0];                                 /* (ld_mem[0..1]: KS_LEN floats in a row) */
    gs_v.buf = ld_mem[2];
    gt_dx = gt_dy = 0.0f;
    bq_bandpass(&gb[0], 100.0f, 6.0f);                  /* A0, the air in the body through the soundhole */
    bq_bandpass(&gb[1], 200.0f, 9.0f);                  /* T1, the top's first mode */
    bq_bandpass(&gb[2], 400.0f, 4.0f);                  /* a higher top mode: presence */
    for (i = 0; i < 3; i++)
        gb[i].z1 = gb[i].z2 = 0.0f;
    nadaswaram_init();
    vx_tone(VX_NADASWARAM, 0, neutral);
    vx_tone(VX_GUITAR, 0, neutral);
}

void vx_silence(void)                     /* (the voice and the ensemble as they were chosen) */
{
    int v = ld.voice, t = temple;
    vx_init();
    vx_lead(v);
    temple = t;
}

void vx_levels(float t, float m, float l, float r)
{
    lv_tanpura = fm_clampf(t, 0.0f, 1.0f);
    lv_mridangam = fm_clampf(m, 0.0f, 1.0f);
    lv_lead = fm_clampf(l, 0.0f, 1.0f);
    lv_reverb = fm_clampf(r, 0.0f, 1.0f);
}

/* Keep the optional resonance filters out of the normal concert loop. */
static __attribute__((noinline)) void linked_sample(float tg,float *l,float *r,float *wet)
{
    const int16_t *v=link_settings.v;
    float mid=0, side=0;
    for (int s=0;s<VX_NSTRING;s++) {
        float y=bridge_sample(s,ks_tick(&tp[s]))*(.01f*v[PR_GAIN+s]);
        mid+=y;
        side+=y*TP_PAN[s];
    }
    mid=body_sample(mid,v)*tg;
    side*=tg*.018f*v[PR_WIDTH];
    *l+=.5f*(mid-side);
    *r+=.5f*(mid+side);
    *wet+=mid*(.025f*v[PR_SPACE]);
}

static float glide(float x, float to)     /* once a block */
{
    x += 0.12f * (to - x);
    return fm_fabsf(to - x) < 1e-4f ? to : x;
}

void vx_render(float *l, float *r, int n)
{
    int i, s;
    /* No new strokes within a block. Once the tavil and talam tails are
     * silent, skip all eight idle resonators until the next stroke. */
    int drums = temple || tv_now != 0 || !up_quiet(&tl[0]) || !up_quiet(&tl[1]);
    for (i = 0; !drums && i < 6; i++)
        drums = !up_quiet(&tv[i / 3][i % 3]);
    int melam = drums || ot.fast > 0.5f || ot_env > 0.0f;
    float tg = lv_tanpura * lv_tanpura * 0.9f, send = lv_reverb * 0.35f;
    tg *= room.player[0];
    send *= room.send;
    /* the levels go to where a knob or a preset puts them in about 10 ms: no click */
    static float level[5], beside;
    const float trim = lead_trim[ld.voice] > 0.0f ? lead_trim[ld.voice] : 1.0f, second = fm_maxf(lv_lead, 0.4f);
    float ag = levels_on ? beside : second * second * trim, ag_by;
    const float goal[5] = {tg, send, lv_lead * lv_lead * trim, lv_mridangam, room.width};
    float at[5], by[5], drum[3], drum_by[3];
    /* (ag: the violinist beside the lead, level with it, but still there when the lead is turned down to nothing) */
    beside = glide(ag, second * second * trim);
    ag_by = (beside - ag) / (float)n;
    int moving = 0;
    for (i = 0; i < 5; i++) {
        at[i] = levels_on ? level[i] : goal[i];
        level[i] = glide(at[i], goal[i]);
        by[i] = (level[i] - at[i]) / (float)n;
        moving |= at[i] != goal[i];
    }
    for (i = 0; i < 3; i++) {
        drum[i] = levels_on ? now.player[i + 1] : room.player[i + 1];
        now.player[i + 1] = glide(drum[i], room.player[i + 1]);
        drum_by[i] = (now.player[i + 1] - drum[i]) / (float)n;
        moving |= drum[i] != room.player[i + 1];
    }
    levels_on = 1;
    now.drive = glide(now.drive, room.drive), now.chorus = glide(now.chorus, room.chorus);
    now.echo = glide(now.echo, room.echo), now.air = glide(now.air, room.air);
    int effect = now.drive || now.chorus || now.air || now.echo;
    if (!effect && fx.valid) fx = (effect_t){.left = fx.left, .right = fx.right};
    int strings = !temple && !linked && !tp_rest;       /* the tanpura's block in one run (the temple tests it by the sample) */
    static float tp_out[VX_NSTRING][VX_BLOCK], up_out[5][VX_BLOCK];
    float hz0, step, ahz0, astep;
    if (n > VX_BLOCK)
        n = VX_BLOCK;
    if (n < 1)
        return;
    for (s = 0; strings && s < VX_NSTRING; s++)
        ks_run(&tp[s], tp_out[s], n);
    if (!temple || temple_t < 3 * VX_SR) {
        mr_run(n);
        up_run(&gh[0], up_out[0], n), up_run(&gh[1], up_out[1], n), up_run(&gm, up_out[2], n);
        up_run(&kj[0], up_out[3], n), up_run(&kj[1], up_out[4], n);
    }
    {   /* a delay loop's sounding pitch runs about half a period ahead of its length while the length changes (the
         * read point moves: Doppler), so every voice aims half a period behind along the contour's present slope
         * (measured: the contour test's error is least there, for all three) */
        float aim = ld.target - (ld.target - ld.prev) * 0.5f * (VX_SR / ld.target) / (float)n;
        if (ld.voice == VX_VIOLIN)        /* (a jump to the next note in one bow: no dip past it on the way) */
            aim = fm_clampf(aim, fm_minf(ld.prev, ld.target) * 0.97f, fm_maxf(ld.prev, ld.target) * 1.03f);
        ld.prev = ld.target;
        ld.target = lead_register(fm_clampf(aim, 50.0f, 1600.0f));
    }
    hz0 = ld.hz;
    step = (ld.target - hz0) / (float)n;
    {   /* the accompanying violin aims as the lead does */
        float aim = ac.target - (ac.target - ac.prev) * 0.5f * (VX_SR / ac.target) / (float)n;
        ac.prev = ac.target;
        ac.target = fm_clampf(aim, 50.0f, 1600.0f);
    }
    ahz0 = ac.hz;
    astep = (ac.target - ahz0) / (float)n;
    if (ld.voice == VX_MANDOLIN || ld.voice == VX_CHITRAVINA)
        string_tune(ld.voice,ld.target,ld.on);
    else if (ld.voice == VX_VEENA) {
        veena_tune(ld.target);                          /* (the decay for this block's pitch; the length per sample) */
        if (!ld.on)                                     /* let go: the palm damps the string, -60 dB in 0.4 s */
            vn.g = fm_powf(0.001f, 1.0f / (0.4f * fm_clampf(ld.target, 30.0f, 4000.0f)));
    } else if (ld.voice == VX_GUITAR || ld.voice == VX_SLIDE) {
        guitar_tune(ld.target);
        if (!ld.on)                                     /* the fretting finger lifts: damped, -60 dB in 0.25 s */
            gs_h.g = gs_v.g = fm_powf(0.001f, 1.0f / (0.25f * fm_clampf(ld.target, 30.0f, 4000.0f)));
    }
    static float lead_out[VX_BLOCK], beside_out[VX_BLOCK];
    const int dressed = dress[0].l != 0, dressed2 = dress[1].l && vx_has_violin(ld.voice) && (ac.on || ac.env > 1e-4f);
    if (dressed) {                                      /* (looks.h: the presets past the first) */
        for (i = 0; i < n; i++) lead_out[i] = lead(hz0 + step * (float)(i + 1));
        look_sound(0, lead_out, n);
    }
    if (dressed2) {
        for (i = 0; i < n; i++) {
            ac.env += ((ac.on ? 1.0f : 0.0f) - ac.env) * (ac.on ? 0.0006f : 0.0012f);
            beside_out[i] = backing_violin(ahz0 + astep * (float)(i + 1));
        }
        look_sound(1, beside_out, n);
    }
    for (i = 0; i < n; i++) {
        float L = 0.0f, R = 0.0f, wet = 0.0f, hl, hr;
        if (moving) {
            for (s = 0; s < 5; s++) at[s] += by[s];
            for (s = 0; s < 3; s++) drum[s] += drum_by[s];
        }
        const float lg = at[2], beat = at[3];
        tg = at[0];
        {
            float y = (dressed ? lead_out[i] : lead(hz0 + step * (float)(i + 1))) * lg;
            /* Remove a phase discontinuity on changing synthesis model mid-note.
             * Fade the difference away over 2.9 ms without running both models. */
            if (ais.fade) {
                if (ais.fade == 128)
                    ais.offset = (ais.last - y) * (1.0f / 128);
                y += ais.offset * (float)ais.fade--;
            }
            ais.last = y;
            if (effect) y=colour(y);
            L += y * 0.5f;
            R += y * 0.5f;
            wet += y * 0.8f;
        }
        if (dressed2 || (vx_has_violin(ld.voice) && (ac.on || ac.env > 1e-4f))) {   /* the violin: 6 dB under the lead, to its right
                                                                    * (where the violinist sits, seen from the hall) */
            float y;
            if (dressed2)
                y = beside_out[i];
            else {
                ac.env += ((ac.on ? 1.0f : 0.0f) - ac.env) * (ac.on ? 0.0006f : 0.0012f);
                y = backing_violin(ahz0 + astep * (float)(i + 1));
            }
            y = y * (ag += ag_by) * (0.425f * VN_OUT);   /* (v12: 6 dB under the lead's) */
            L += y * 0.38f;
            R += y * 0.62f;
            wet += y * 0.8f;
        } else if (ld.voice == VX_NADASWARAM && (ac.on || ac.env > 1e-4f)) {   /* the second nadaswaram, the pair's
                                                                            * other: 4 dB under the lead, to its right */
            float y, up = n2.fast > 0.5f ? 1.0f / (0.010f * VX_SR) : 1.0f / (0.075f * VX_SR);
            ac.env += ((ac.on ? 1.0f : 0.0f) - ac.env) * (ac.on ? up : 1.0f / (0.025f * VX_SR));
            ac.env = fm_flush(ac.env);
            if (ac.env > 0.95f)
                n2.fast = 0.0f;
            if (++n2.n >= 32) {
                n2.n = 0;
                n2.wob = fm_flush(n2.wob + 0.018f * (0.052f * frand() - n2.wob));
                n2.shim = fm_flush(n2.shim + 0.018f * (1.09f * frand() - n2.shim));
            }
            y = reed(&n2, (ahz0 + astep * (float)(i + 1)) * (1.0f + n2.wob), ac.env, 1.0f) * (0.035f + 0.025f * ac.vel) *
                (1.0f + n2.shim) * lg * 0.63f;
            L += y * 0.35f;
            R += y * 0.65f;
            wet += y * 0.8f;
        }
        if (temple && !tp_rest && tp[0].env + tp[1].env + tp[2].env + tp[3].env < 1e-5f) {
            for (s = 0; s < VX_NSTRING; s++) {   /* (rung out under the ottu, -100 dB: put to rest, not computed) */
                int j;
                for (j = 0; j < KS_LEN; j++)
                    tp[s].buf[j] = 0.0f;
                tp[s].lp = tp[s].last = tp[s].env = 0.0f;
            }
            tp_rest = 1;
        }
        if (linked && !tp_rest)
            linked_sample(tg,&L,&R,&wet);
        else if (!tp_rest) {
#ifdef __clang__
#pragma clang loop unroll(full)
#endif
            for (s=0;s<VX_NSTRING;s++) {
                float y=(strings?tp_out[s][i]:ks_tick(&tp[s]))*tg;
                L+=y*(.5f-.5f*TP_PAN[s]);
                R+=y*(.5f+.5f*TP_PAN[s]);
                wet+=y;
            }
        }
        if (temple && temple_t < 3 * VX_SR)
            temple_t++;
        {
            int concert = !temple || temple_t < 3 * VX_SR;   /* (in the temple no stroke reaches them: rung out, at rest) */
            float d = concert ? mridangam(i) * beat * drum[0] : 0.0f, g = concert ? ghatam() * beat * drum[1] : 0.0f,
                  k = concert ? kanjira() * beat * drum[2] : 0.0f;
            L += d * 0.52f + g * 0.38f + k * 0.62f;  /* (the ghatam to the right, the kanjira to the left) */
            R += d * 0.48f + g * 0.62f + k * 0.38f;
            if (melam) {
                float tv_, tl_ = drums ? talam() * beat * drum[2] : 0, o = ottu() * tg;
                if (!drums)
                    tv_ = 0;
                else if (!tv_odd) {                                 /* (the tavils every other sample, half a sample late) */
                    tv_was = tv_now;
                    tv_now = tavils();
                    tv_ = 0.5f * (tv_was + tv_now) * beat;
                } else
                    tv_ = tv_now * beat;
                L += tv_ * 0.55f + tl_ * 0.4f + o * 0.5f;   /* (the tavil a little left, the talam to the right) */
                R += tv_ * 0.45f + tl_ * 0.6f + o * 0.5f;
                wet += (d + g + k + tv_ + tl_) * 0.3f + o;
            } else
                wet += (d + g + k) * 0.3f;
            tv_odd ^= 1;
        }
        if (effect) {
            /* Band-limit the ambient return alongside the echo. */
            fx.input += wet*at[1];
            if (!fx.count) {
                hall(.25f*fx.input,&hl,&hr,4);
                fx.input=0;
                fx.dl=.25f*(hl-fx.left);
                fx.dr=.25f*(hr-fx.right);
            }
            hl = fx.left += fx.dl;
            hr = fx.right += fx.dr;
        } else
            {
            hall(wet * at[1], &hl, &hr,1);
            fx.left = hl, fx.right = hr;      /* (where an effect turned on takes it up) */
        }
        float side = .5f*(hl-hr)*(at[4]-1);
        hl += side; hr -= side;
        L += hl * 0.5f;
        R += hr * 0.5f;
        dc_yl = fm_flush(L - dc_xl + 0.9985f * dc_yl);   /* DC blocker */
        dc_xl = L;
        dc_yr = fm_flush(R - dc_xr + 0.9985f * dc_yr);
        dc_xr = R;
        l[i] = fm_tanhf(dc_yl);                         /* (transparent at the mix's level; bounds the sum) */
        r[i] = fm_tanhf(dc_yr);
    }
    ld.hz = ld.target;
    ld.target = ld.prev;                                /* (the aim was this block's alone) */
    ac.hz = ac.target;
    ac.target = ac.prev;
}

int vx_ok(void)                            /* NaN and Inf spread through a sum: one test covers the state */
{
    float sum = dc_yl + dc_yr;
    int s, i;
    for (s = 0; s < VX_NSTRING; s++) {
        sum += tp[s].lp + tp[s].env;
        for (i = 0; i < KS_LEN; i += 7)
            sum += ks_mem[s][i];
    }
    for (s = 0; s < FDN_N; s++)
        sum += fdn_lp[s];
    for (s = 0; s < MR_NV; s++)
        for (i = 0; i < MR_NM; i++)
            sum += mr[s].re[i] + mr[s].im[i];
    sum += th.amp + th.ph + th.tlp + mr_level + upa_sum();
    sum += vn_mid.z1 + vn_lp;
    sum += backing.last + backing.level + backing.attack + backing.offset;
    sum += ais.ph + ais.attack + ais.soft + ais.stop + ais.last + ais.offset;
    sum += ais.air.z1 + ais.bridge.z1 + ais.nose.z1 + ais.cone.z1 + ais.top.z1;
    sum += ve.lp + ve.y[0] + ve.y[1] + ve.y[2];
    for (i = 0; i < S2_N; i++)
        sum += s2.y[i][0] + s2.y[i][1] + s2.g[i];
    sum += s2.ph + s2.pitch + s2.jaw + s2.wave[0] + s2.wave[1] + s2.noise.z1;
    sum += live.wob + live.shim + live.tide + live.body[0].z1 + live.body[1].z1 + live.body[2].z1;
    sum += vn.lp + lb.lp + ld.env + ld.hz + lb.hill.z1 + lb.hill.z2;
    sum += ab.lp + ab.hill.z1 + ab.hill.z2 + ac.env + ac.hz + gs_h.lp + gs_v.lp + gt_dy;
    sum += lb.nz + lb.bo + lb.ce + lb.ch + ab.nz + ab.bo + ab.ce + ab.ch + ld.fc + ld.fs + ld.fch + ld.fn1 + ld.fn2;
    sum += ng.ph + ng.lp + ng.hy + ng.wob + ng.shim + ot.ph + ot.lp + ot.hy + ot.wob + ot_env + temple_sum() + n2.ph + n2.lp + n2.hy + n2.wob;
    for (i = 0; i < 5; i++)
        sum += ng.f[i].z1 + ng.f[i].z2 + ot.f[i].z1 + ot.f[i].z2 + n2.f[i].z1 + n2.f[i].z2;
    for (i = 0; i < 3; i++)
        sum += gb[i].z1 + gb[i].z2;
    for (i = 0; i < DL_LEN; i += 7)
        sum += ld_mem[0][i] + ld_mem[1][i] + ld_mem[2][i] + ld_mem[3][i] + vn_mem[i];
    for (i=0;i<7;i++) sum+=sympathetic_bank[i].z1+sympathetic_bank[i].z2;
    sum+=family.p+family.body+family.wind+pn.v[0].m[0].re+pn.v[1].m[0].re+pn.v[2].m[0].re+pn.kre[0]+pn.lp+morsing.env+morsing.re+morsing.im+morsing.re2+morsing.im2+jt.b[0].re[0]+jt.lp;
    return finite(sum+solo.phase+solo.filter+solo.pick+solo.motion+solo.ring+fx.last+sax.ph+sax.wob+sax.shim+sax.drift+sax.lag+sax.vib+sax.n1+sax.n2+sax.last);
}
