/* SPDX-License-Identifier: GPL-3.0-only */
/* The jalatharangam: porcelain bowls of water struck with two thin sticks. Included by family.h.
 * Measured on four recordings of three or more players (docs/JALATHARANGAM.md): a bowl's modes keep one family of
 * ratios, spread by its water, so each swara has its own colour; a bowl rings on for about a second under the next
 * ones; the higher modes die first; each mode is a near pair, which shimmers; a long note is kept alive by strokes. */
#define BOWLS 6
#define BOWL_MODES 7            /* the longest ringing first: the note and its near twin, the second's pair, 3rd, 4th, 5th */
typedef struct {
    float hz, ratio[BOWL_MODES], c[BOWL_MODES], s[BOWL_MODES], re[BOWL_MODES], im[BOWL_MODES];
    int n;                      /* modes still sounding */
} bowl_t;
static struct {
    bowl_t b[BOWLS];
    int now, count, hand;
    uint32_t rs;
    float tick, lp, hp;    /* the stick's knock */
    float pulse, wait, left;    /* samples: between strokes of a held note, to the next one, to the note's end */
    float vel;
} jt;

static float jt_dice(void) { jt.rs = jt.rs * 1664525u + 1013904223u; return (float)(int32_t)jt.rs * (1.0f / 2147483648.0f); }

static void bowls_reset(void)
{
    for (int i = 0; i < BOWLS; i++)
        jt.b[i].n = 0, jt.b[i].hz = 0.0f;
    jt.now = jt.count = jt.hand = 0;
    jt.rs = 7041u;
    jt.tick = jt.lp = jt.hp = jt.pulse = jt.wait = jt.left = jt.vel = 0.0f;
}

/* turn and decay a sample, for the bowl at hz */
static void bowl_tune(bowl_t *b, float hz, const float *k)
{
    static const float T60[BOWL_MODES] = {1.15f, 1.0f, 0.80f, 0.70f, 0.50f, 0.36f, 0.25f};
    float ring = fm_exp2f(1.2f * k[3]) * fm_clampf(fm_sqrtf(700.0f / hz), 0.7f, 1.3f);
    b->hz = hz;
    for (int i = 0; i < BOWL_MODES; i++) {
        float t = fm_minf(hz * b->ratio[i], 0.45f * VX_SR) * (1.0f / VX_SR);
        float g = fm_expf(-6.9078f / (T60[i] * ring * VX_SR));
        b->c[i] = g * fm_sin_turns(t + 0.25f), b->s[i] = g * fm_sin_turns(t);
    }
}

static void bowl_strike(float hz, float vel, const float *k)
{
    /* how far the water spreads the modes, 0..1, by the swara above Sa (each bowl size covers a few swaras: more water,
     * a lower note and a wider spread) */
    static const float WATER[12] = {0.62f, 0.52f, 0.42f, 0.30f, 0.16f, 0.02f, 0.95f, 0.80f, 0.50f, 0.14f, 0.75f, 0.45f};
    static const float LEVEL[BOWL_MODES] = {0.72f, 0.28f, 0.62f, 0.32f, 0.68f, 0.38f, 0.20f};
    bowl_t *b = &jt.b[0];
    float quiet = 1e9f, hard = 0.55f + 0.6f * vel, amp;
    int i, found = 0;
    hz *= 4.0f;                 /* the bowls lie two octaves over the voice's Sa (measured: Sa near 745 Hz) */
    while (hz > 2100.0f)
        hz *= 0.5f;
    for (i = 0; i < BOWLS && !found; i++) {
        bowl_t *q = &jt.b[i];
        float e = q->n ? fm_fabsf(q->re[0]) + fm_fabsf(q->im[0]) + fm_fabsf(q->re[1]) + fm_fabsf(q->im[1]) : 0.0f;
        if (q->hz > 0.0f && fm_fabsf(hz / q->hz - 1.0f) < 0.02f)
            b = q, found = 1;
        else if (e < quiet)
            quiet = e, b = q;
    }
    if (!found || b->n == 0) {
        float st = 12.0f * fm_log2f(hz / sa_hz) + 0.5f, w, twin;
        int step = (int)(st + 120.0f) % 12;
        w = fm_clampf(WATER[step] + 0.35f * k[2], 0.0f, 1.2f);
        twin = 0.0025f + 0.0002f * (float)((step * 7) % 12);      /* 0.25-0.47 %: no two bowls shimmer alike */
        b->ratio[0] = 1.0f, b->ratio[1] = 1.0f + twin;
        b->ratio[2] = 2.06f + 0.55f * w, b->ratio[3] = b->ratio[2] * (1.0f + 1.3f * twin);
        b->ratio[4] = 3.44f + 1.30f * w, b->ratio[5] = 5.09f + 2.15f * w, b->ratio[6] = 6.99f + 3.4f * w;
        for (i = 0; i < BOWL_MODES; i++)
            b->re[i] = b->im[i] = 0.0f;
    }
    bowl_tune(b, hz, k);
    for (i = 0; i < BOWL_MODES; i++) {
        amp = vel * LEVEL[i] * (1.0f + 0.16f * jt_dice());        /* (where the stick lands) */
        if (i > 1)
            amp *= hard * (1.0f + (k[1] > 0.0f ? 0.35f : 0.55f) * k[1]);
        if (hz * b->ratio[i] > 0.4f * VX_SR)
            amp = 0.0f;
        b->re[i] *= 0.8f, b->im[i] *= 0.8f;                       /* the stick's touch damps what still rings */
        b->re[i] += amp;                                          /* (into the velocity: the sound itself does not jump) */
    }
    b->n = BOWL_MODES;
    jt.now = (int)(b - jt.b);
    jt.tick = vel * hard * (1.0f + (k[0] > 0.0f ? 0.5f : 0.8f) * k[0]);
}

/* a held note: strokes a pulse apart after the first has rung for two, alternate sticks, swelling a little */
static void bowls_note(float hz, float vel, const float *k)
{
    bowl_strike(hz, vel, k);
    jt.vel = vel, jt.hand = 0, jt.wait = 2.0f * jt.pulse;
}

static float bowls_sound(float hz, const float *k)
{
    float y = 0.0f, n;
    int i, j;
    jt.wait -= 1.0f, jt.left -= 1.0f;
    if (ld.on && jt.pulse > 0.0f && jt.wait <= 0.0f && jt.left > 0.8f * jt.pulse) {
        jt.hand++;
        bowl_strike(hz, jt.vel * (jt.hand & 1 ? 0.56f : 0.68f) * (1.0f + 0.03f * (float)(jt.hand < 6 ? jt.hand : 6)) *
                    (1.0f + 0.08f * jt_dice()), k);
        jt.wait = jt.pulse * (1.0f + 0.03f * jt_dice()) + jt.wait;
    }
    if ((jt.count++ & 31) == 0) {
        bowl_t *b = &jt.b[jt.now];
        float at = hz * 4.0f;
        while (at > 2100.0f)
            at *= 0.5f;
        if (ld.on && b->n && fm_fabsf(at / b->hz - 1.0f) > 0.0005f && fm_fabsf(at / b->hz - 1.0f) < 0.4f)
            bowl_tune(b, at, k);                                  /* the water stirred: GAMAKA over its middle */
        for (i = 0; i < BOWLS; i++) {
            b = &jt.b[i];
            while (b->n && fm_fabsf(b->re[b->n - 1]) + fm_fabsf(b->im[b->n - 1]) < 2e-5f)
                b->n--, b->re[b->n] = b->im[b->n] = 0.0f;         /* (rung out, -90 dB) */
        }
    }
    for (i = 0; i < BOWLS; i++) {
        bowl_t *b = &jt.b[i];
        for (j = 0; j < b->n; j++) {
            float re = b->re[j] * b->c[j] - b->im[j] * b->s[j];
            b->im[j] = b->re[j] * b->s[j] + b->im[j] * b->c[j];
            b->re[j] = re;
            y += b->im[j];
        }
    }
    if (jt.tick > 1e-4f) {      /* the stick: a knock of about 2 ms, most of it at 3-8 kHz */
        n = jt.tick * jt_dice();
        jt.tick *= 0.982f;
        jt.lp += 0.62f * (n - jt.lp);
        jt.hp += 0.30f * (jt.lp - jt.hp);
        y += 1.3f * (jt.lp - jt.hp);
    } else
        jt.tick = 0.0f;
    return 0.33f * y;
}
