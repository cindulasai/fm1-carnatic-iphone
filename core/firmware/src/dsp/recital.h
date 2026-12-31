/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by voices.c. Preset offsets are relative to centred controls.
 * The string voices reuse the existing veena delay memory, never concurrently. */
static struct {
    float drone[4], player[4], feedback, damping, width, send;
    float drive, chorus, echo, air, mellow;
    int slap;                              /* the echo is one quick return, not a train of them */
} room, now;                              /* what the knobs say; the same on its way there (glide) */
/* the players turned all the way down by the PLAYERS preset and knobs: bit 0 the mridangam (or first tavil), 1 the ghatam
 * (second tavil), 2 the kanjira (talam), 3 the tanpura (ottu) */
int vx_muted(void)
{
    return (room.player[1] < .01f) | (room.player[2] < .01f) << 1 | (room.player[3] < .01f) << 2 | (room.player[0] < .01f) << 3;
}
static float drone_control(int i) { return room.drone[i]; }

#define FX_LEN 4096
static float history[FX_LEN] VX_POOL;
typedef struct { int w, valid, count; float phase, last, tap, sum, wet, step, input, left, right, dl, dr, loud, inv, low, round; } effect_t;
static effect_t fx;

static void choose_morsing(int enabled);
void vx_scene(int part, int ch, const float t[4])
{
    if ((unsigned)ch >= (part <= VX_PLAYERS ? 6u : 8u)) ch = 0;
    if (part == VX_DRONE) {
        static const float shape[][4] = {
            {0}, {-.6f,.9f,-.9f,.9f}, {.1f,-.85f,1,-.3f},
            {.35f,.5f,-.75f,.2f}, {-1,.7f,-.6f,-.6f}, {1,-.2f,-.1f,1}
        };
        for (int i=0;i<4;i++) room.drone[i] = knob_span(shape[ch][i],t[i],1,-1,1);
    } else if (part == VX_HALL) {
        static const float hall[][4] = {
            {1,.55f,.86f,1}, {.2f,.55f,.15f,7}, {1.35f,.8f,.925f,5},
            {1.5f,.3f,.945f,5}, {1.5f,.1f,.75f,9}, {.9f,.93f,.6f,5}
        };
        room.width = hall[ch][0]*(1+.65f*t[0]);
        room.damping = knob_span(hall[ch][1],-t[1],.26f,.09f,.93f);
        room.feedback = knob_span(hall[ch][2],t[2],.085f,.15f,.945f);
        room.send = fm_clampf(ch ? hall[ch][3]*(1+t[3]) : hall[ch][3]+t[3],0,9);
    } else if (part == VX_PLAYERS) {
        static const float mix[][4] = {{1,1,1,1},{1,0,0,0},{1,1,0,0},{1,1,1,0},{1,1,0,1},{1,1,1,1}};
        choose_morsing(ch==5);
        for (int i=0;i<4;i++) room.player[i] = knob_span(mix[ch][i],t[i],1,0,1.5f);
    } else if (part == VX_FX) {
        static const float preset[][4] = {{0},{.5f,0,0,0},{0,.85f,0,.1f},{0,0,.8f,0},{0,.25f,0,1},
                                          {1,0,0,.2f},{.2f,0,1,.1f},{.1f,.7f,.95f,.3f}};
        float a[4];
        for (int i=0;i<4;i++) a[i]=ch ? knob_span(preset[ch][i],t[i],1,0,1) : 0;
        room.drive=a[0]; room.chorus=a[1]; room.echo=a[2]; room.air=a[3];
        room.slap=ch==6, room.mellow=ch==1 ? .9f : 0;
    }
}

/* Lead only. A fractional 12–19 ms modulated tap and a 285 ms decaying repeat.
 * Valid length prevents old phrases leaking back in after bypass. */
static float delays(float y)
{
    int w=fx.w;
    int back=room.slap ? 1210 : 3142;
    float e=fx.valid>=back ? history[(w-back)&(FX_LEN-1)] : 0;
    history[w]=y+(room.slap ? .1f : .55f)*now.echo*e;
    fx.w=(w+1)&(FX_LEN-1);
    if (fx.valid<FX_LEN) fx.valid++;
    if (!(w&15)) {
        fx.phase+=64*.38f/VX_SR;
        if (fx.phase>=1) fx.phase-=1;
        fx.tap=169.5f+37.5f*fm_sinf(FM_TWO_PI*fx.phase);
    }
    int k=(int)fx.tap;
    float c=0;
    if (fx.valid>k+1) {
        float a=history[(w-k)&(FX_LEN-1)], b=history[(w-k-1)&(FX_LEN-1)];
        c=a+(fx.tap-k)*(b-a);
    }
    return now.chorus*.8f*c+now.echo*.72f*e;
}

static float colour(float y)
{
    /* Average into the 11.025 kHz delay lines. Keep the dry path, air and
     * cubic soft clipper at 44.1 kHz. The cubic has zero slope at the clamp. */
    fx.sum+=y;
    if (++fx.count==4) {
        fx.step=(delays(fx.sum*.25f)-fx.wet)*.25f;
        fx.sum=0;
        fx.count=0;
    }
    fx.wet+=fx.step;
    float edge=y-fx.last;
    fx.last=y;
    if (now.drive>0) {                     /* (as much of it for a soft note as for a loud one) */
        fx.low+=.045f*(y-fx.low);          /* (the lowest partials stay out of it: they would swallow the rest) */
        float h=y-fx.low;
        fx.loud=fm_maxf(fm_fabsf(h),fx.loud*.9997f);
        if (!fx.count) fx.inv=2.5f/(fx.loud+1e-4f);
        float x=fm_clampf(fx.inv*h,-1,1);
        y+=now.drive*(.68f*fx.loud*x*(1.5f-.5f*x*x)-h);
    }
    if (room.mellow>0) y-=room.mellow*(y-(fx.round+=.12f*(y-fx.round)));
    return y+5*now.air*edge-now.chorus*.25f*y+fx.wet;
}

static float colour_knob[3][4];
static bq_t sympathetic_bank[7];
typedef struct {
    float bore, phase, filter, pick, motion, previous, sum, ring, step;
    int count;
} solo_t;
static solo_t solo;

void vx_resonance(int i,float hz)
{
    if ((unsigned)i<7) bq_bandpass(&sympathetic_bank[i],hz*4,100);
}

static void recital_tone(int v,int ch,const float t[4])
{
    static const float preset[3][5][4] = {
        {{0},{-.4f,-.3f,.25f,.35f},{.5f,.65f,-.15f,-.4f},{.3f,-.45f,-.25f,.5f},{-.2f,.2f,.75f,.25f}},
        {{0},{.65f,-.25f,.3f,-.15f},{-.55f,.2f,-.55f,.25f},{.25f,.75f,.4f,.1f},{.45f,.35f,-.2f,.65f}},
        {{0},{.5f,-.6f,.35f,-.2f},{0,-.25f,.6f,.1f},{-.1f,.6f,-.45f,.6f},{.9f,-.4f,0,.2f}}
    };
    int j=v-VX_MANDOLIN;
    for (int i=0;i<4;i++)
        colour_knob[j][i]=knob_span(preset[j][ch][i],t[i],1,-1,1);
}

static void string_tune(int v,float hz,int on)
{
    const float *t=colour_knob[v-VX_MANDOLIN];
    int m=v==VX_MANDOLIN;
    ks_tune(&vn,hz,m ? .84f+.13f*t[1] : .76f+.11f*t[2],
            on ? (m ? 6+3*t[2] : 8+4*t[3]) : .24f);
    vn.jaw=m ? 0 : .65f+.55f*t[0];
}
static void string_attack(int v,float hz,float velocity)
{
    const float *t=colour_knob[v-VX_MANDOLIN];
    int m=v==VX_MANDOLIN;
    float p=m ? t[0] : t[2];
    string_tune(v,hz,1);
    ks_pluck(&vn,.46f*velocity,(.16f-.095f*p)*(1+.16f*hand.spot),(.055f+.04f*p)*(1+.3f*hand.push));
    solo.pick=.06f*velocity*(1+.8f*p)*(1+.3f*hand.push);
    solo.previous=hz;
}

static float string_sound(int v,float hz)
{
    const float *t=colour_knob[v-VX_MANDOLIN];
    vn.delay=fm_clampf(VX_SR/hz-(1-vn.a)/vn.a,2,KS_LEN-4);
    float y=ks_tick(&vn);
    solo.pick=fm_flush(solo.pick*.991f);
    if (v==VX_MANDOLIN) {
        /* Opposite travelling waves sampled at the pickup. */
        float d=vn.delay*(.24f+.14f*t[3]);
        int k=(int)d;
        float a=vn.buf[(vn.w-1-k)&(KS_LEN-1)],b=vn.buf[(vn.w-2-k)&(KS_LEN-1)];
        float diff=y-(a+(d-k)*(b-a));
        solo.filter+= (.48f+.31f*t[1])*(diff-solo.filter);
        return fm_tanhf(1.8f*(solo.filter+.22f*diff+solo.pick*frand()));
    }
    /* Contact rustle follows bar speed. Ring can be turned entirely off. */
    solo.motion+=.008f*(fm_minf(1,500*fm_fabsf(hz-solo.previous)/hz)-solo.motion);
    solo.previous=hz;
    float direct=y+.5f*solo.pick*frand()+solo.motion*(1+t[0])*.035f*y*frand();
    /* The resonant bank tracks only low strings. Average four input samples,
     * run the seven modes at 11025 Hz and interpolate their joint return. */
    solo.sum+=y;
    if (++solo.count==4) {
        float resonant=0;
        for (int i=0;i<7;i++) resonant+=bq_tick(&sympathetic_bank[i],solo.sum*.25f);
        solo.step=(resonant-solo.ring)*.25f;
        solo.count=0;
        solo.sum=0;
    }
    solo.ring+=solo.step;
    return 1.9f*direct+(.65f+.65f*t[1])*solo.ring;
}

/* The saxophone (docs/SAXOPHONE.md): one cycle of the real horn's overtones, from soft to hard blown and from note to
 * note (sax_data.h), and what the player does with it: the note opens dark and blooms, air hisses through the reed, no
 * two cycles are quite alike, a held note gets a late vibrato and a phrase may start a little under its note. */
#include "sax_data.h"
static struct {
    float ph, zone, dyn, lag, slow, steady, vib, bend, vph;   /* the cycle; where in the tables; the held note */
    float wob, shim, drift, rough, reed, chiff, scoop, tilt, n1, n2, last;
    int zi, di, cnt;
    float zf, df;
} sax;

static void sax_reset(void)
{
    sax.ph = sax.lag = sax.steady = sax.vib = sax.wob = sax.shim = sax.drift = sax.rough = sax.reed = sax.chiff = sax.scoop = 0;
    sax.n1 = sax.n2 = sax.last = sax.dyn = sax.zone = sax.df = sax.zf = 0;
    sax.slow = sax.bend = sax.tilt = 1;
    sax.zi = sax.di = sax.cnt = 0;
}

static void sax_attack(float hz, float vel, int fresh)
{
    sax.chiff = (0.6f + 0.4f * vel) * (1.0f + 0.25f * hand.spot);
    sax.steady = 0;
    if (fresh) {
        sax.slow = hz;
        sax.scoop = 1;
        sax.lag = 0;
    }
}

static float sax_sound(float hz, float env, float vel, float breath)
{
    const float *t = colour_knob[2];
    float press = env * vel * breath, y, air, u, a, b, n;
    int i, k;
    if ((sax.cnt++ & 31) == 0) {                  /* 1378 times a second */
        float off = hz / fm_maxf(sax.slow, 1.0f) - 1.0f, z, d;
        sax.slow += 0.02f * (hz - sax.slow);
        sax.steady = off < 0.006f && off > -0.006f ? sax.steady + 1 : 0;   /* (a moving gamaka is left as it is) */
        sax.vib += 0.004f * ((sax.steady > 420 ? 1.0f : 0.0f) - sax.vib) * (sax.steady ? 1.0f : 8.0f);
        sax.vph += 4.9f * 32.0f / VX_SR * (1.0f + 0.1f * sax.drift);
        if (sax.vph >= 1) sax.vph -= 1;
        u = sax.vib * fm_sinf(FM_TWO_PI * sax.vph);
        sax.wob += 0.03f * (0.010f * frand() - sax.wob);
        sax.shim += 0.02f * (3.2f * frand() - sax.shim);
        sax.drift += 0.004f * (6.0f * frand() - sax.drift);
        sax.scoop = fm_flush(sax.scoop * 0.975f);
        /* (the jaw lets the pitch fall further than it lifts it) */
        sax.bend = 1.0f + 0.0085f * (u - 0.2f * sax.vib) + sax.wob * 0.5f - 0.034f * sax.scoop;
        sax.lag += 0.035f * (press - sax.lag);    /* (the overtones follow the breath, 20 ms behind) */
        z = 12.0f / 4.0f * fm_log2f(hz * (1.0f / 92.4986f)) + 0.22f * sax.shim;   /* (each overtone wavers by itself) */
        d = 2.6f * sax.lag - 0.35f + 0.55f * t[1] + 0.22f * u + 0.12f * sax.drift;
        sax.zone = fm_clampf(z, 0, SAX_ZONES - 1.001f);
        sax.dyn = fm_clampf(d, 0, 1.999f);
        sax.zi = (int)sax.zone, sax.zf = sax.zone - (float)sax.zi;
        sax.di = (int)sax.dyn, sax.df = sax.dyn - (float)sax.di;
        sax.tilt = 1.0f + 0.10f * u + 0.05f * sax.shim;
    }
    sax.ph += hz * sax.bend * (1.0f / VX_SR);
    if (sax.ph >= 1) {
        sax.ph -= 1;
        sax.reed = 0.035f * (0.5f + press) * frand();   /* (the reed: no two cycles alike) */
    }
    u = sax.ph * SAX_N;
    i = (int)u & (SAX_N - 1), k = (i + 1) & (SAX_N - 1), u -= (float)(int)u;
    {
        const int16_t *p = SAX_WAVE[sax.zi][sax.di], *q = SAX_WAVE[sax.zi][sax.di + 1],
                      *r = SAX_WAVE[sax.zi + 1][sax.di], *s = SAX_WAVE[sax.zi + 1][sax.di + 1];
        float g = sax.zf, h = sax.df;
        a = (1 - h) * (float)p[i] + h * (float)q[i], b = (1 - h) * (float)r[i] + h * (float)s[i];
        y = a + g * (b - a);
        a = (1 - h) * (float)p[k] + h * (float)q[k], b = (1 - h) * (float)r[k] + h * (float)s[k];
        y += u * (a + g * (b - a) - y);
    }
    sax.rough += 0.03f * (sax.reed - sax.rough);
    y *= (1.0f / 6200.0f) * (1.0f + sax.rough) * sax.tilt;
    /* breath: hiss from about 700 Hz to 5 kHz, through the reed while it is open; more of it blown softly, and a puff
     * as the tongue lets go */
    n = frand();
    sax.n1 += 0.5f * (n - sax.n1);
    sax.n2 += 0.1f * (sax.n1 - sax.n2);
    air = sax.n1 - sax.n2;
    sax.chiff = fm_flush(sax.chiff * 0.9988f);
    air *= (0.075f + 0.07f * t[0]) * (1.25f - 0.45f * sax.dyn) * (1.0f + 0.35f * y) + 0.30f * sax.chiff * (1.0f + 0.5f * t[0]);
    /* the bell lifts the top, the warm hand rounds it */
    a = y - sax.last;
    sax.last = y;
    y += (0.9f + 0.8f * t[3]) * a;
    y += air;
    solo.filter += (0.72f - 0.42f * t[2]) * (y - solo.filter);
    y = solo.filter;
    return 0.17f * press * (1.35f - 0.12f * sax.dyn) * y;
}
