/* SPDX-License-Identifier: GPL-3.0-only */
/* The analog synth: one fat voice in the manner of the three-oscillator instruments of about 1970. Included by family.h.
 * Two saws a few cents apart and a square an octave below them, none locked to another, a mixer that is driven, a four-stage low-pass ladder with
 * its emphasis (each stage a transistor pair: it rounds what is loud), and a contour that opens the filter at each new
 * note (docs/SYNTH.md). It plays the raga's own pitch: the saws lie as far above it as below. */
#define SY_STEP 16                        /* the contour and the filter's place: every 16 samples, the filter glides between */
static struct {
    float ph[3], s[4], g, dg, k, dk, env, inv, drift[2];
    int n, rising;
} sy;
static struct { float saw2, pulse, sub, octave, open, emphasis, sweep, fall, floor, drive, detune, level, rise; } sy_c;

static void synth_reset(void) { const __typeof__(sy) z = {0}; sy = z; sy.ph[1] = .12f, sy.ph[2] = .11f; }

static void synth_tone(int ch, const float k[4])
{
    static const float C[VX_CHARACTERS][13] = {
    /*   saw2 pulse  sub  oct  open  emph sweep  fall floor drive cents level rise */
        {.95f,  0, .60f, 2.f, 3.0f, 1.2f, 2.8f, .55f, .42f, 1.0f,  9.0f, 1.20f, .15f},    /* FAT LEAD */
        {.90f,  0, .55f, 1.f, 1.9f, 2.0f, 3.3f, .32f, .16f, 1.3f,  8.0f, 1.00f, .20f},    /* DEEP BASS */
        {.95f,  0, .30f, 2.f, 1.2f, 1.0f, 3.2f, 1.2f, .62f, 0.9f, 10.0f, 1.40f, .012f},   /* BRASS: the filter opens slowly, a lip's attack */
        {.10f,  0, .10f, 2.f, 0.7f, 2.8f, 0.6f, .60f, .50f, 0.7f,  2.0f, 2.40f, .08f},    /* WHISTLE: the ladder almost sings the note */
        {.90f, .8f,.70f, 1.f, 2.2f, 2.9f, 3.4f, .50f, .25f, 2.2f, 11.0f, 0.68f, .20f},    /* GROWL */
    };
    const float *c = C[(unsigned)ch < VX_CHARACTERS ? ch : 0];
    float fat = k[3];
    sy_c.saw2 = c[0], sy_c.pulse = c[1], sy_c.octave = c[3], sy_c.fall = c[7], sy_c.floor = c[8], sy_c.level = c[11], sy_c.rise = c[12];
    sy_c.sub = c[2] * (1 + .7f * fat);
    sy_c.open = c[4] + 1.6f * k[0];
    sy_c.emphasis = fm_clampf(c[5] + 1.2f * k[1], 0, 3.6f);     /* (4 sings by itself: a raga has no room for that note) */
    sy_c.sweep = c[6] * (1 + .9f * k[2]);
    sy_c.drive = c[9] * (1 + .35f * fat);
    sy_c.detune = c[10] * (1 + .8f * fat) * .000577623f * .5f;  /* cents to a ratio, half to each side */
}

static void synth_strike(void) { sy.rising = 1; }              /* the contour starts from where it is, as those did */

#define SY_IN .45f
#define SY_BIAS .12f                      /* the pairs are not quite even: a little of the second partial, warmth */
static inline float sy_pair(float x)                           /* a transistor pair, near enough: tanh's shape to 1.5, then flat */
{
    x = fm_clampf(x, -1.5f, 1.5f);
    return x - x * x * x * (1.0f / 6.75f);
}
static inline float sy_corner(float ph, float d, float inv)    /* rounds a wave's jump over two samples, or it folds back as noise */
{
    if (ph < d) { ph *= inv; return ph + ph - ph * ph - 1; }
    if (ph > 1 - d) { ph = (ph - 1) * inv; return ph * ph + ph + ph + 1; }
    return 0;
}
static inline float sy_saw(float ph, float d, float inv) { return 2 * ph - 1 - sy_corner(ph, d, inv); }
static inline float sy_turn(float ph) { return ph >= 1 ? ph - 1 : ph; }

static float synth_sound(float hz)
{
    float d = hz * sy_c.octave * (1.0f / VX_SR), d1, d2, d3 = .5f * d;
    if (!sy.n) {
        if (sy.rising) {
            sy.env += sy_c.rise * (1.2f - sy.env);
            if (sy.env >= 1) sy.env = 1, sy.rising = 0;
        } else sy.env += ((ld.on ? sy_c.floor : 0) - sy.env) * ((float)SY_STEP / VX_SR) * 3 / sy_c.fall;
        for (int i = 0; i < 2; i++)                            /* the old oscillators wander, each by itself: a cent or two */
            sy.drift[i] += .0012f * (frand() - sy.drift[i]);
        /* the filter follows the note two thirds of the way: high notes stay round, low ones speak */
        float place = sy_c.open + sy_c.sweep * sy.env * (.55f + .45f * ld.vel) - .33f * fm_log2f(hz * (1.0f / 220));
        /* (never below the note itself, or the lowest CUTOFF would silence it) */
        float w = fm_minf(hz * sy_c.octave * fm_exp2f(fm_maxf(place, .5f)), 12000.0f) * (FM_TWO_PI * .5f / VX_SR);
        w = w * (1 + w * w * .3333f);                          /* tan */
        sy.dg = (w / (1 + w) - sy.g) * (1.0f / SY_STEP);
        sy.dk = (sy_c.emphasis - sy.k) * (1.0f / SY_STEP);
        sy.inv = 1 / d;
    }
    if (++sy.n == SY_STEP) sy.n = 0;
    sy.g += sy.dg, sy.k += sy.dk;
    float spread = sy_c.detune + .03f * sy.drift[0], inv = sy.inv;
    d1 = d * (1 + spread), d2 = d * (1 - spread), d3 *= 1 + .0009f + .03f * sy.drift[1];   /* (the octave below is not locked either) */
    sy.ph[0] = sy_turn(sy.ph[0] + d1), sy.ph[1] = sy_turn(sy.ph[1] + d2), sy.ph[2] = sy_turn(sy.ph[2] + d3);
    float x = sy_saw(sy.ph[0], d1, inv) + sy_c.saw2 * sy_saw(sy.ph[1], d2, inv);
    if (sy_c.pulse > 0) x -= sy_c.pulse * sy_saw(sy_turn(sy.ph[1] + .22f), d2, inv);
    x += sy_c.sub * (sy_saw(sy.ph[2], d3, 2 * inv) - sy_saw(sy_turn(sy.ph[2] + .5f), d3, 2 * inv));
    x = SY_IN * sy_pair(.30f * sy_c.drive * x);                /* the mixer's own overload, then into the ladder below its knee:
                                                                * a ladder driven flat out sounds like an organ */

    /* the ladder, its loop solved within the sample: four equal stages, the last fed back to the first */
    float g = sy.g, h = 1 - g, k = sy.k, *s = sy.s;
    float held = h * (s[3] + g * (s[2] + g * (s[1] + g * s[0]))), g2 = g * g;
    float u = (x * (1 + .45f * k) - k * held) / (1 + k * g2 * g2);       /* (the emphasis thins the bass: some of it given back) */
    for (int i = 0; i < 4; i++) {
        float v = g * (sy_pair(u + SY_BIAS) - SY_BIAS * (1 - SY_BIAS * SY_BIAS * (1.0f / 6.75f)) - s[i]);
        u = v + s[i];
        s[i] = fm_flush(u + v);
    }
    return sy_c.level * (1 / SY_IN) * u;
}
