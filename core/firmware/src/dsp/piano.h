/* SPDX-License-Identifier: GPL-3.0-only */
/* The keyboard: a struck grand piano. Included by family.h.
 * Measured on the University of Iowa's recordings of a Steinway, G3 to G5 at three touches (docs/KEYBOARD.md): each
 * overtone's level where the hammer lands, the stiff strings' stretch, a quick first decay and a long quiet second one,
 * the hammer's knock on the soundboard. A new note's key goes down as the last one's damper falls. The pitch wheel
 * bends the sounding note only: the gamaka is inside the stroke. */
#define PIANO_NOTES 3           /* the one held and two under their dampers */
#define PIANO_MODES 14
#define PIANO_STEP 32           /* samples between turns of the envelopes */
typedef struct {
    float hz, stretch, level, up, beat;
    float turn_c[PIANO_MODES], turn_s[PIANO_MODES];     /* one sample's turn, without its decay */
    struct piano_mode { float re, im, c, s; } m[PIANO_MODES];
    float fast[PIANO_MODES], slow[PIANO_MODES], qf[PIANO_MODES], qs[PIANO_MODES], was[PIANO_MODES];
    int n, held;                /* overtones still sounding */
    int live;
    float ahead[PIANO_STEP];    /* its samples up to the next turn of the envelopes */
} piano_note_t;
static struct {
    piano_note_t v[PIANO_NOTES];
    int now, knock;             /* samples the knock still sounds */
    uint32_t count;
    float kc[2], ks[2], kre[2], kim[2];                 /* the soundboard's knock */
    float felt, lp;
    uint32_t rs;
} pn;

static uint8_t pn_tines;                   /* the E PIANO preset: a tine and its tone bar, few overtones, the bell gone at once */
static float piano_dice(void) { pn.rs = pn.rs * 1664525u + 1013904223u; return (float)(int32_t)pn.rs * (1.0f / 2147483648.0f); }

static void piano_reset(void)
{
    int i;
    for (i = 0; i < PIANO_NOTES; i++)
        pn.v[i].n = pn.v[i].held = pn.v[i].live = 0, pn.v[i].hz = pn.v[i].level = 0.0f;
    pn.now = pn.knock = 0, pn.count = 0;
    pn.rs = 5519u;
    pn.felt = pn.lp = 0.0f;
    for (i = 0; i < 2; i++)
        pn.kre[i] = pn.kim[i] = pn.kc[i] = pn.ks[i] = 0.0f;
}

/* The stiff strings' overtones run sharp of the harmonics; the whole note is set a little under so that the ear's pitch,
 * the middle of them, sits on the sruti (a tuner does the same). */
static void piano_tune(piano_note_t *p, float hz)
{
    int i;
    p->hz = hz;
    for (i = 0; i < p->n; i++) {
        float k = (float)(i + 1), t = fm_minf(k * hz * (1.0f + 0.5f * p->stretch * (k * k - 11.0f)), 0.45f * VX_SR) * (1.0f / VX_SR);
        p->turn_c[i] = fm_sin_turns(t + 0.25f), p->turn_s[i] = fm_sin_turns(t);
    }
}

static float piano_envelope(piano_note_t *p, int i)     /* the three strings of a note part, and beat, as they ring on */
{
    return p->fast[i] + p->slow[i] * (1.0f + (i & 1 ? -0.25f : 0.25f) * p->beat);
}

/* The note's samples from `at` to the next turn of its envelopes. Overtone by overtone: nothing in its turn changes until
 * then, so it stays in the registers (sample by sample the three notes took twice the time). */
static void piano_run(piano_note_t *p, int at)
{
    int i;
    float *x = p->ahead;
    p->live = p->n > 0;
    if (!p->live)
        return;
    for (i = at; i < PIANO_STEP; i++)
        x[i] = 0.0f;
#define PIANO_LOAD(j) float a##j = m[j].re, b##j = m[j].im, c##j = m[j].c, s##j = m[j].s
#define PIANO_TURN(j) im = a##j * s##j + b##j * c##j, a##j = a##j * c##j - b##j * s##j, b##j = im, y += im
#define PIANO_SAVE(j) m[j].re = a##j, m[j].im = b##j
    struct piano_mode *m = p->m, *end = m + p->n;
    for (; m + 2 <= end; m += 2) {                        /* (two to a pass: four do not fit the registers) */
        PIANO_LOAD(0); PIANO_LOAD(1);
        for (i = at; i < PIANO_STEP; i++) {
            float im, y = x[i];
            PIANO_TURN(0); PIANO_TURN(1);
            x[i] = y;
        }
        PIANO_SAVE(0); PIANO_SAVE(1);
    }
    for (; m < end; m++) {
        PIANO_LOAD(0);
        for (i = at; i < PIANO_STEP; i++) {
            float im, y = x[i];
            PIANO_TURN(0);
            x[i] = y;
        }
        PIANO_SAVE(0);
    }
#undef PIANO_LOAD
#undef PIANO_TURN
#undef PIANO_SAVE
    for (i = at; i < PIANO_STEP; i++) {
        p->up += 0.012f * (1.0f - p->up);                 /* (the felt leaves the string in about 4 ms) */
        x[i] = p->level * p->up * x[i];
    }
}

static void piano_strike(float hz, float vel, const float *k)
{
    /* dB under the strongest, the first 14 overtones: soft, middling, hard; at C3, G3, C4, G4, C5, G5 */
    static const int8_t DB[6][3][PIANO_MODES] = {
        {{-7,0,-10,-9,-37,-24,-21,-41,-48,-48,-42,-44,-53,-59}, {-9,0,-8,-6,-33,-19,-10,-26,-33,-19,-23,-26,-30,-22},
         {-9,0,-8,-7,-31,-20,-8,-23,-26,-15,-21,-18,-29,-16}},
        {{0,-2,-10,-19,-21,-27,-41,-56,-48,-48,-59,-47,-54,-45}, {0,-1,-2,-10,-14,-12,-15,-30,-20,-30,-32,-23,-35,-37},
         {0,0,0,-9,-10,-11,-9,-22,-10,-16,-22,-12,-20,-18}},
        {{0,-19,-32,-31,-35,-59,-58,-60,-60,-60,-60,-60,-60,-60}, {0,-8,-19,-20,-16,-30,-31,-47,-49,-60,-57,-55,-60,-60},
         {0,-5,-19,-16,-10,-23,-25,-33,-28,-36,-43,-35,-38,-40}},
        {{0,-13,-28,-35,-42,-43,-48,-60,-60,-60,-60,-60,-60,-60}, {0,-7,-16,-17,-18,-23,-26,-26,-50,-54,-48,-59,-57,-60},
         {0,-6,-14,-18,-17,-19,-23,-19,-44,-42,-39,-45,-43,-47}},
        {{0,-37,-46,-56,-60,-60,-60,-60,-60,-60,-60,-60,-60,-60}, {0,-27,-31,-51,-46,-60,-60,-60,-60,-60,-60,-60,-60,-60},
         {0,-25,-20,-33,-27,-40,-52,-38,-54,-60,-51,-60,-60,-60}},
        {{0,-36,-48,-41,-57,-60,-60,-60,-60,-60,-60,-60,-60,-60}, {0,-25,-44,-37,-54,-60,-60,-60,-60,-60,-60,-60,-60,-60},
         {0,-17,-28,-30,-39,-47,-52,-53,-50,-60,-60,-60,-60,-60}}};
    static const float KNOCK[2] = {112.0f, 228.0f};
    piano_note_t *p;
    float z, d, a[PIANO_MODES], sum = 0.0f, first, hard;
    int i, zi, di;
    pn.v[pn.now].held = 0;                                /* the last key let go: its damper falls */
    pn.now = (pn.now + 1) % PIANO_NOTES;
    p = &pn.v[pn.now];
    z = fm_clampf(1.7143f * fm_log2f(hz * (1.0f / 130.813f)), 0.0f, 4.999f);
    d = fm_clampf(2.6f * (vel - 0.3f) + 0.9f * k[1] + 0.25f * k[0], 0.0f, 1.999f);
    zi = (int)z, z -= (float)zi, di = (int)d, d -= (float)di;
    p->beat = p->up = 0.0f, p->held = 1;
    p->n = PIANO_MODES;
    while (p->n > 1 && hz * (float)p->n > 5200.0f)
        p->n--;
    for (i = 0; i < p->n; i++) {
        float lo = (float)DB[zi][di][i] + d * (float)(DB[zi][di + 1][i] - DB[zi][di][i]);
        float hi = (float)DB[zi + 1][di][i] + d * (float)(DB[zi + 1][di + 1][i] - DB[zi + 1][di][i]);
        a[i] = fm_db2lin(lo + z * (hi - lo) + 1.5f * piano_dice() + (i < 2 ? 3.0f * k[2] : 0.0f));
        if (pn_tines) {
            static const float TINE[PIANO_MODES] = {1.0f, 0.34f, 0.07f, 0.03f, 0, 0, 0.16f, 0.05f};
            a[i] = TINE[i] * (i > 5 ? 0.4f + vel : 1.0f);
        }
        sum += a[i] * a[i];
    }
    p->level = vel * 0.62f / fm_sqrtf(sum);
    p->stretch = 0.00032f * fm_exp2f(1.05f * fm_log2f(hz * (1.0f / 261.63f)));
    first = 2.1f * fm_exp2f(-0.75f * fm_log2f(hz * (1.0f / 261.63f))) * fm_exp2f(0.8f * k[3]);
    for (i = 0; i < p->n; i++) {
        float t = first / (1.0f + 0.16f * (float)i), q = 6.9078f * PIANO_STEP / VX_SR;
        p->fast[i] = 0.74f * a[i], p->slow[i] = 0.26f * a[i];
        if (pn_tines && i > 5) t *= 0.12f, p->slow[i] = 0.0f;
        p->qf[i] = fm_expf(-q / t), p->qs[i] = fm_expf(-q / (6.0f * t));
        p->m[i].re = p->m[i].im = 0.0f;
        p->m[i].re = p->was[i] = piano_envelope(p, i);      /* (each from its zero: the string is struck, not plucked) */
    }
    piano_tune(p, hz);
    for (i = 0; i < p->n; i++)
        p->m[i].c = p->turn_c[i], p->m[i].s = p->turn_s[i];
    if (pn.count % PIANO_STEP)
        piano_run(p, (int)(pn.count % PIANO_STEP));
    hard = vel * (1.0f + (k[0] > 0.0f ? 1.0f : 0.8f) * k[0]);
    for (i = 0; i < 2; i++) {                             /* measured: 17 dB under the note, -60 dB in 0.16 s */
        float t = KNOCK[i] * (1.0f + 0.04f * piano_dice()) * (1.0f / VX_SR), g = fm_expf(-6.9078f / (0.16f * VX_SR));
        pn.kc[i] = g * fm_sin_turns(t + 0.25f), pn.ks[i] = g * fm_sin_turns(t);
        pn.kre[i] += (i ? 0.10f : 0.13f) * hard * (1.0f + 0.7f * k[2]);
    }
    pn.felt = 0.10f * hard;
    pn.knock = 8820;                                      /* (0.2 s: 75 dB down) */
}

static float piano_sound(float hz, const float *k)
{
    float y = 0.0f, n;
    int i, j, at = (int)(pn.count++ % PIANO_STEP);
    if (!at) {
        for (j = 0; j < PIANO_NOTES; j++) {
            piano_note_t *p = &pn.v[j];
            float damp = 1.0f, over = 1.0f;
            p->live = 0;
            if (!p->n)
                continue;
            if (j == pn.now && !ld.on)
                p->held = 0;
            if (!p->held)                                 /* the damper: -60 dB in 0.22 s; RING up, the pedal half down */
                damp = fm_expf(-6.9078f * PIANO_STEP / VX_SR / (0.22f * fm_exp2f(3.0f * fm_maxf(k[3], -0.6f)))), over = 1.0f - 0.2f * (1.0f - damp);
            else if (fm_fabsf(hz - p->hz) > 0.0001f * hz)
                piano_tune(p, hz);                        /* (the wheel) */
            p->beat = fm_sin_turns((float)(pn.count & 65535) * (1.0f / 65536.0f));
            for (i = 0; i < p->n; i++) {
                float e, g;
                p->fast[i] *= p->qf[i] * damp, p->slow[i] *= p->qs[i] * damp;
                damp *= over;                             /* (the felt takes the high ones first) */
                e = piano_envelope(p, i);
                if (e < 1e-9f)
                    e = p->was[i] = 1e-9f, p->m[i].re = p->m[i].im = p->fast[i] = p->slow[i] = 0.0f;
                g = 1.0f + (e / p->was[i] - 1.0f) * (1.0f / PIANO_STEP);
                p->was[i] = e;
                p->m[i].c = g * p->turn_c[i], p->m[i].s = g * p->turn_s[i];
            }
            while (p->n && p->was[p->n - 1] * p->level < 1.2e-4f)
                p->n--;                                   /* (65 dB and more under the note: gone) */
            piano_run(p, 0);
        }
    }
    for (j = 0; j < PIANO_NOTES; j++)
        if (pn.v[j].live)
            y += pn.v[j].ahead[at];
    for (i = 0; i < 2 && pn.knock > 0; i++) {
        float re = pn.kre[i] * pn.kc[i] - pn.kim[i] * pn.ks[i];
        pn.kim[i] = pn.kre[i] * pn.ks[i] + pn.kim[i] * pn.kc[i];
        pn.kre[i] = re;
        y += pn.kim[i];
    }
    if (pn.knock > 0) {
        n = pn.felt * piano_dice();
        pn.felt *= 0.994f;
        pn.lp += 0.22f * (n - pn.lp);
        y += pn.lp;
        if (--pn.knock == 0)
            pn.felt = pn.lp = pn.kre[0] = pn.kre[1] = pn.kim[0] = pn.kim[1] = 0.0f;
    }
    return 0.84f * y;
}
