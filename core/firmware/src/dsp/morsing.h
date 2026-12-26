/* THE MORSING, in the kanjira's seat: a steel tongue tuned to Sa, plucked before the mouth. Fitted to Srirangam Kannan's
 * solo in Sruthilaya and checked against A. Ganeshan's (docs/MORSING.md). The tongue's thirty overtones hardly change;
 * the mouth is a narrow resonance that lifts the overtone it is tuned to by about 20 dB and slides to another, and a
 * wider, weaker one that falls from 3 kHz after the pluck. The breath is never quite even. */
enum { MG_N = 512, MG_H = 30 };
#define MG_LIFT 8.5f                      /* the mouth over the bare tongue */
#define MG_LIFT2 2.2f                     /* the second band, */
#define MG_BW2 190.0f                     /* and its width */
#define MG_BW 78.0f                       /* its width, Hz: the neighbouring overtones stay 10-14 dB under */
/* the bare tongue's overtones, dB */
static const int8_t MG_DB[MG_H] = {14, 15, 10, 12, 6, 6, 8, 10, 11, 11, 10, 6, 5, 3, 2, -3, 1, 1, 0, 0, 0, -1, -3, -6, -6,
                                   -12, -11, -12, -10, -13};
static float mg_wave[MG_N + 1];           /* one swing of the tongue */
typedef struct {
    int enabled, stop, slide;             /* samples: the finger still on the tongue; until the mouth moves */
    float p, fast, slow, dfast, dslow, vel, env;
    float hz, to, re, im, c, s;           /* the mouth: its pitch, where it goes, its ring */
    float hz2, re2, im2, c2, s2;          /* its second band */
    float air, airto;
    int n, k;
} mg_t;
static mg_t morsing;

static void choose_morsing(int enabled)
{
    if (morsing.enabled != enabled) morsing.fast = morsing.slow = morsing.env = morsing.vel = 0;
    morsing.enabled = enabled;
}

static void morsing_init(void)
{
    static const mg_t quiet;
    int i, h;
    morsing = quiet;
    morsing.air = morsing.airto = 1;
    for (i = 0; i <= MG_N; i++)
        mg_wave[i] = 0;
    for (h = 1; h <= MG_H; h++) {
        float a = .0120f * fm_db2lin((float)MG_DB[h - 1]);
        for (i = 0; i <= MG_N; i++) {     /* (the phases spread, so the swing has no spike) */
            float t = (float)(h * i % MG_N) * (1.0f / MG_N) + .017f * (float)(h * h % 59);
            mg_wave[i] += a * fm_sin_turns(t - (float)(int)t);
        }
    }
}

static float mg_mouth(float hz)           /* the mouth sits on an overtone of the tongue, the nearest to hz */
{
    return sa_hz * (float)(int)(hz / sa_hz + .5f);
}

/* thom: a round mouth, ringing. Gumki: from there it opens. Nam: open. Ki: choked at once. */
static void morsing_stroke(int k, float vel)
{
    static const float AT[4] = {720, 720, 1310, 1020};
    int i = k - VX_KJ_BASS;
    float d = mr_spot(&mr_dice[2], 1.3f), roll = mr_roll(&mr_dice[2]);
    morsing.k = i;
    morsing.vel = vel * d;
    morsing.stop = 130;                   /* (the finger stops the tongue for 3 ms, then lets it go) */
    morsing.hz = morsing.to = mg_mouth(AT[i]);
    morsing.hz2 = 3050.0f + 150.0f * roll;
    morsing.slide = i == 1 ? 2600 : (int)(VX_SR * (.37f + .13f * roll));
    morsing.n = 0;
}

static float morsing_tick(void)
{
    float x, w, r = 1 - 3.14159f * MG_BW / VX_SR, r2 = 1 - 3.14159f * MG_BW2 / VX_SR, t, e;
    int i;
    if (morsing.stop) {
        morsing.fast *= .966f, morsing.slow *= .966f;
        if (!--morsing.stop) {
            morsing.fast = .5f * morsing.vel, morsing.slow = .5f * morsing.vel;
            morsing.dfast = t60_mul(morsing.k == 3 ? .13f : .28f);
            morsing.dslow = t60_mul(morsing.k == 3 ? .13f : 1.7f);
        }
    } else if (morsing.fast + morsing.slow < .0003f)
        return 0;
    if (morsing.slide && !--morsing.slide)
        morsing.to = mg_mouth(morsing.k == 1 ? 1310.0f : morsing.k == 0 ? 1020.0f : 720.0f);
    if (!(morsing.n & 4095))                                    /* (a new breath each 93 ms) */
        morsing.airto = mr_spot(&mr_dice[2], 1.6f);
    if (!(morsing.n++ & 15)) {
        morsing.air += .008f * (morsing.airto - morsing.air);
        morsing.hz += .022f * (morsing.to - morsing.hz);        /* (10 to 90 % in about 35 ms) */
        t = morsing.hz * (1.0f / VX_SR);
        morsing.c = r * fm_sin_turns(t + .25f), morsing.s = r * fm_sin_turns(t);
        morsing.hz2 += .002f * (2700.0f - morsing.hz2);
        t = morsing.hz2 * (1.0f / VX_SR);
        morsing.c2 = r2 * fm_sin_turns(t + .25f), morsing.s2 = r2 * fm_sin_turns(t);
    }
    morsing.fast *= morsing.dfast, morsing.slow *= morsing.dslow;
    e = morsing.fast + morsing.slow;
    morsing.env += .02f * (e - morsing.env);
    morsing.p += sa_hz * (1.0f / VX_SR);
    if (morsing.p >= 1) morsing.p -= 1;
    t = morsing.p * MG_N, i = (int)t, t -= (float)i;
    x = morsing.env * (mg_wave[i] + t * (mg_wave[i + 1] - mg_wave[i]));
    w = morsing.re * morsing.c - morsing.im * morsing.s + x;
    morsing.im = morsing.re * morsing.s + morsing.im * morsing.c;
    morsing.re = w;
    e = morsing.re2 * morsing.c2 - morsing.im2 * morsing.s2 + x;
    morsing.im2 = morsing.re2 * morsing.s2 + morsing.im2 * morsing.c2;
    morsing.re2 = e;
    return x + morsing.air * (2 * MG_LIFT * (1 - r) * w + 2 * MG_LIFT2 * (1 - r2) * e);
}
