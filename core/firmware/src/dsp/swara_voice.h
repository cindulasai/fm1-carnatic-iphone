/* SPDX-License-Identifier: GPL-3.0-only */
/* Vocal: a man, a woman, a boy and a girl, fitted to measured Carnatic singing (docs/VOCAL.md).
 * One cycle of measured-shape air flow, pressed when loud and breathy when soft, drives six throat resonances side by
 * side, so a hum, a closed lip and an open aa are one tract moving. The raga owns the pitch; what is added is the
 * small unsteadiness of a person holding a note. sv holds the FX page. */
#include "singer_data.h"
static struct { float diction, air, warmth, open, scale, level, note_ms; } sv;
#define S2_N 6                             /* chest, then five formants */
typedef struct { float f[S2_N], b[S2_N], g[S2_N], level; } s2_vowel_t;
/* fitted to the held swaras of two teachers (sa ga ma pa dha; ri ni): Hz, Hz, dB [docs/VOCAL.md] */
static const s2_vowel_t S2_TRACT[2][2]={{        /* a man; a woman, whose throat scaled is the boy's and the girl's */
    {{129,659,1418,2893,3411,3709},{99,119,280,212,186,132},{-21.3f,0,-3.5f,4.7f,7.3f,8},1.23f},
    {{199,480,2457,2868,3873,3767},{159,263,351,359,176,430},{-.7f,0,14.1f,19.8f,22,16.8f},.27f}},{
    {{231,731,1760,2850,3314,4294},{90,90,345,356,156,240},{-12.7f,0,-2.2f,-6,10.1f,15},.85f},
    {{315,492,1711,3095,3155,4764},{90,90,114,195,415,185},{-3.3f,0,-11.5f,15.9f,17.2f,20.9f},.5f}}};
/* a consonant: closed until `hold` ms, open by `hold`+`rise`; what still sounds when closed (voice below 400 Hz, to
 * 1200, above); where F2 and F3 start; its noise: centre, q, level, from, to; the breath after it; the dip in pitch */
typedef struct { char c; float hold, rise, low, mid, high, f2, f3, nf, nq, nl, n0, n1, breath, dip; } s2_cons_t;
static const s2_cons_t S2_CONS[2][10]={{          /* the man's; the woman's */
    {'S',95,62, 0,0,0, 1500,2600, 6300,1.1f,.07f, 0,91, .5f,0},
    {'R',39,70, .66f,.09f,.04f, 1350,1750, 0,1,0, 0,0, 0,.02f},
    {'G',58,28, .19f,.17f,.02f, 1900,2300, 1850,2.2f,.17f, 53,66, 0,.016f},
    {'M',53,64, .72f,.05f,0, 950,2300, 0,1,0, 0,0, 0,.004f},
    {'P',95,70, 0,0,0, 900,2300, 900,.7f,.12f, 90,103, .5f,0},
    {'D',56,56, .42f,0,0, 1600,2600, 3600,1,.1f, 51,64, .9f,.016f},
    {'N',68,44, .64f,.22f,.11f, 1700,2600, 0,1,0, 0,0, 0,.004f},
    {'d',24,30, .42f,.10f,.06f,   1650,2600, 3000,1.0f,.045f,20,30,  0,  .010f},    /* da: soft, voiced, no breath */
    {'t',30,22, 0,0,0,            1600,2600, 3900,1.0f,.12f, 24,37,  .4f, 0},
    {'h',46,24, .80f,.14f,.10f,   1600,2500, 0,1,0,0,0,              0,  .004f},    /* the n of nam and na */
},{
    {'S',95,46, 0,.03f,0, 1500,2600, 6300,1.1f,.06f, 0,91, .5f,0},
    {'R',26,34, .62f,.36f,.13f, 1350,1750, 0,1,0, 0,0, 0,.02f},
    {'G',40,37, .2f,0,.04f, 1900,2300, 1850,2.2f,.18f, 35,48, 0,.016f},
    {'M',63,61, .63f,0,.06f, 950,2300, 0,1,0, 0,0, 0,.004f},
    {'P',95,48, 0,0,0, 900,2300, 900,.7f,.12f, 90,103, .5f,0},
    {'D',48,31, .25f,.09f,.14f, 1600,2600, 3600,1,.08f, 43,56, .9f,.016f},
    {'N',56,49, .53f,.09f,0, 1700,2600, 0,1,0, 0,0, 0,.004f},
    {'d',24,30, .42f,.10f,.06f,   1650,2600, 3000,1.0f,.045f,20,30,  0,  .010f},    /* da: soft, voiced, no breath */
    {'t',30,22, 0,0,0,            1600,2600, 3900,1.0f,.12f, 24,37,  .4f, 0},
    {'h',46,24, .80f,.14f,.10f,   1600,2500, 0,1,0,0,0,              0,  .004f},    /* the n of nam and na */
}};
typedef struct {
    float ph, x1, x2, y[S2_N][2], a1[S2_N], a2[S2_N], g[S2_N], goal[S2_N];
    float ahead, row, breath, burst, pitch, slow, nerve, mid, wave[2], push[3], sway[S2_N], jit, shim, jaw, rate, scoop, held, high, touch, close, rest, sip;
    const s2_cons_t *c, *nx;               /* this syllable's consonant; the next one's */
    float lead;                            /* how far the mouth has closed for it, before its beat */
    bq_t noise;
    uint32_t seed;
    int free, tan, o, coda;                /* an alapana or a tanam; a tanam; its vowel an o; it ends in m */
    float kick;                            /* a stressed syllable's push from above */
    int last;                              /* the lips close on this ending */
} singer_t;
static singer_t s2;

static void swara_reset(void)
{
    uint32_t seed=s2.seed ? s2.seed : 0x6d2b79f5u;
    s2=(singer_t){0};
    s2.seed=seed;
    s2.shim=1;
}

static void swara_tone(int voice,int ch,const float t[4])
{
    static const float tract[]={1,.96f,1.05f,.99f,1.025f};
    /* the man, woman, girl and boy; the pitch is the raga's for all */
    static const struct { float tract, breath, warmth, gain; } singer[]={
        {1,1,0,.97f}, {1.13f,1.18f,.14f,.93f}, {1.29f,1.32f,-.17f,.82f}, {1.21f,.88f,-.32f,.83f}
    };
    int i=voice==VX_SWARA?0:1+voice-VX_SWARA_WOMAN;
    sv.diction=1.09f+.52f*t[0];
    sv.air=singer[i].breath*(.029f+.024f*t[1])*(ch==3?1.9f:1);
    sv.warmth=singer[i].warmth+.55f*t[2]+(ch==1?.25f:ch==2?-.25f:0);
    sv.open=t[3]*.075f+(ch==2?.05f:ch==4?.025f:0);
    sv.scale=(1+.45f*(tract[ch]-1))*singer[i].tract;
    sv.level=singer[i].gain*(ch==3?.9f:ch==2?1.05f:1);
}

static void swara_init(void)
{
    const float neutral[4]={0};
    swara_tone(VX_SWARA,0,neutral);
    sv.note_ms=500;
    s2.seed=0;
}

void vx_swara_length(int ms) { sv.note_ms=(float)ms; }

void vx_swara_seek(int samples)
{
    if (vx_singer(ld.voice)) ld.vo.ct=samples>10*44100?10*44100:samples;
}

static float sv_ramp(float t,float start,float slope)
{
    float u=fm_clampf((t-start)*slope,0,1);
    return u*u*(3-2*u);
}

static void swara_free(int on) { s2.free=on; s2.tan=s2.o=s2.coda=0; s2.kick=0; }
void vx_alapana_syll(int c) { swara_free(1); ld.vo.syl=c; }
void vx_tanam_syll(int c,float stress)
{
    swara_free(1);
    s2.tan=1;
    s2.o=c=='O'||c=='o';
    s2.coda=s2.o||c=='N'||c=='T';
    s2.kick=stress*.014f;
    ld.vo.syl=c=='t'||c=='T'||c=='O' ? 't' : c=='n'||c=='N'||c=='o' ? 'h' : 0;
}
void vx_alapana_join(float mark) { s2.touch=mark; }
void vx_alapana_breath(void) { if (s2.free) s2.rest=1; }

static const s2_cons_t *s2_cons(int c)
{
    for (int i=0;i<10;i++) if (S2_CONS[ld.voice!=VX_SWARA][i].c==c) return &S2_CONS[ld.voice!=VX_SWARA][i];
    return 0;
}

/* the swara after this one: a singer's mouth closes for it while this one still sounds */
void vx_swara_next(int c) { s2.nx=s2_cons(c); }

static void swara_begin(int fresh)
{
    vo_t *v=&ld.vo;
    int c=v->syl;
    v->cons=c;
    v->ct=v->cnt=0;
    s2.c=s2_cons(c);
    /* half of a quick swara at least is its vowel */
    s2.rate=(1000.0f/VX_SR)/(fm_clampf(sv.note_ms*(1.0f/260),.25f,1)*(1+.06f*lrand(&s2.seed)));
    if (s2.c && s2.c->nf>0) bq_bandpass(&s2.noise,s2.c->nf,s2.c->nq);
    if (s2.lead<=0) s2.noise.z1=s2.noise.z2=0;
    s2.ahead=s2.c ? .5f*s2.c->hold*s2.lead : 0;           /* (closed already: it opens nearer the beat) */
    s2.lead=0;
    s2.nx=0;
    if (fresh) s2.scoop=.030f+.012f*lrand(&s2.seed);      /* the voice arrives from half a semitone under */
    s2.held=0;
    s2.touch=s2.close=s2.rest=s2.sip=0;
    if (s2.free) s2.last=lrand(&s2.seed)>.2f;             /* two phrases in five end on a hum: nam */
}

/* every 32 samples: the tract, the breath, the hand-made steadiness */
static void swara_control(float hz)
{
    vo_t *v=&ld.vo;
    const s2_cons_t *c=s2.c;
    float t=v->ct*s2.rate+s2.ahead, open=1, high=1, glide=0, dip=0;
    int front=v->cons=='R'||v->cons=='N';
    const s2_vowel_t *V=&S2_TRACT[ld.voice!=VX_SWARA][front];
    s2.burst=0;
    float breath=1;
    if (c) {
        open=sv_ramp(t,c->hold,1/c->rise);
        high=sv_ramp(t,c->hold+6,1/(c->rise+16));          /* (measured: the bright part comes 20 ms after) */
        glide=1-sv_ramp(t,c->hold-6,.016f);
        dip=c->dip*(1-sv_ramp(t,c->hold,.02f))*sv_ramp(t,0,.05f);
        float edge=c->c=='S' ? .06f : .4f;
        s2.burst=c->nl*sv.diction*sv_ramp(t,c->n0,edge)*(1-sv_ramp(t,c->n1-1/edge*.5f,edge));
        breath+=4*c->breath*sv_ramp(t,c->hold-6,.1f)*(1-sv_ramp(t,c->hold+18,.025f));
    }
    const s2_cons_t *x=ld.on ? s2.nx : 0;
    if (x) {
        float w=fm_clampf(.29f*sv.note_ms,18,150);
        s2.lead=sv_ramp(1000.f*v->ct/VX_SR,sv.note_ms-w,1/w);
        dip+=x->dip*s2.lead;
        if (x->c=='S' && s2.lead>.3f) {
            if (s2.burst<=0) bq_bandpass(&s2.noise,x->nf,x->nq);
            s2.burst=x->nl*sv.diction*(s2.lead-.3f);
        }
    } else s2.lead=0;
    float hum=0;
    s2.held+=32/VX_SR;
    /* the lungs and the folds are never still: a slow unevenness, louder being brighter too */
    s2.push[0]+=.012f*(lrand(&s2.seed)*.35f-s2.push[0]);
    s2.push[1]+=.020f*(s2.push[0]-s2.push[1]);
    s2.push[2]+=.030f*(s2.push[1]-s2.push[2]);     /* (smoothed twice: a shaking faster than lungs move is a grain) */
    float push=s2.push[2];
    float loud=ld.env*ld.vel*(.45f+.55f*ld.brs)*(1+1.5f*push);
    float ee=front, mouth=0, lift=1.7f;    /* (swara names: as loud as the line they grow from, measured 2026-12-26) */
    if (s2.free) {
        /* An alapana: a voice's push, the mouth opening as the note grows and as it climbs; ri opens to aa; a joined
         * note is marked by the throat, not cut; the end sinks a little and may close to a hum. */
        float up=fm_clampf((hz-(ld.voice==VX_SWARA?185:370))*(ld.voice==VX_SWARA?1/185.f:1/370.f),-.5f,1);
        loud=fm_minf(loud*1.3f+.08f*up,1);
        ee*=1-sv_ramp(s2.held,.22f,3.2f);
        mouth=.07f*up-(c?.10f:.05f)*(1-sv_ramp(s2.held,.05f,3))-.16f*s2.close;
        s2.touch*=.955f;
        if (s2.tan) {
            /* the chest behind it; a run on aa is sung with the jaw; nam, tom close to a hum before the next stroke */
            loud=fm_minf(loud+.10f,1);
            mouth-=.16f*s2.touch;
            if (s2.coda) hum=sv_ramp(1000.f*v->ct/VX_SR,sv.note_ms-fm_clampf(sv.note_ms*.42f,50,260),sv.note_ms>400?.006f:.025f);
        }
        lift=(1+.22f*up)*(1-.30f*s2.touch)*(1.12f-.12f*sv_ramp(s2.held,0,8));
        if (!ld.on) {
            s2.close+=.045f*(1-s2.close);
            if (s2.last) hum=s2.close;
            dip+=.028f*s2.close;
        }
        if (s2.rest>0) {                   /* breathing in: a third of a second, after a tenth */
            s2.rest+=32/VX_SR;
            float u=s2.rest-1.07f;
            s2.sip=.095f*sv_ramp(u,0,9)*(1-sv_ramp(u,.17f,6));
            if (u>.4f) s2.rest=s2.sip=0;
        }
    }
    s2.high=(1-.60f*fm_clampf((hz-190)*(1.0f/690),0,1))*(1+.25f*fm_minf(sv.warmth,0));    /* a high or a bright note needs less push */
    s2.row=fm_clampf((2.75f-1.75f*loud+.7f*sv.warmth-.8f)*(1/.5f),0,2.99f);
    s2.breath=0.006f*(sv.air*(1/.029f))*breath*(1+1.2f*(1-loud));
    /* pitch: slow drift, a middle flutter, and once a note is held a faint uneven sway (docs/VOCAL.md) */
    s2.slow+=.006f*(lrand(&s2.seed)*.050f-s2.slow);
    s2.nerve+=.030f*(lrand(&s2.seed)*.06f-s2.nerve);
    s2.mid+=.045f*(s2.nerve-s2.mid);       /* (a muscle follows it, smoothly) */
    s2.wave[0]+=.0236f*s2.wave[1]+.00036f*lrand(&s2.seed);
    s2.wave[1]-=.0236f*s2.wave[0]+.012f*s2.wave[1];
    s2.scoop*=.968f;
    s2.kick*=.983f;
    float alive=s2.free?1.5f:1;            /* (measured: a singer's held note wanders 15 cents) */
    s2.pitch=(s2.slow+s2.mid+s2.wave[0]*sv_ramp(s2.held,.35f,1.6f))*alive-s2.scoop-dip+s2.kick;
    s2.jaw+=.004f*(lrand(&s2.seed)*.75f-s2.jaw);
    float jaw=1+sv.open+s2.jaw+.05f*(loud-.55f)+mouth;
    const s2_vowel_t *A=s2.free?&S2_TRACT[ld.voice!=VX_SWARA][0]:V;     /* (ee slides toward aa in an alapana only) */
    for (int f=0;f<S2_N;f++) {
        float F=A->f[f]+ee*(V->f[f]-A->f[f]), g=A->g[f]+ee*(V->g[f]-A->g[f])+(f==3||(f>3&&ld.voice!=VX_SWARA)?4.5f:f>3?1.0f:f==2?2.5f:0);
        s2.sway[f]+=.014f*(lrand(&s2.seed)*.30f-s2.sway[f]);      /* the tongue and the throat, each its own */
        F*=1+s2.sway[f];
        if (f==1) F*=jaw;
        if (f==2) F*=front?1:1+.5f*s2.jaw;
        if (s2.o && f && f<3) F*=f==1?.70f:.66f;     /* tom, nom: the lips round */
        if (c && f==2) F+=(c->f2-F)*glide;
        if (c && f==3) F+=(c->f3-F)*glide*.6f;
        if (c && f==1) F+=(300-F)*glide*.7f;
        if (x && f==1) F+=(300-F)*s2.lead*.5f;
        if (x && f==2) F+=(x->f2-F)*s2.lead*.8f;
        if (x && f==3) F+=(x->f3-F)*s2.lead*.5f;
        if (f) F*=ld.voice==VX_SWARA ? sv.scale : sv.scale*(1/1.13f);
        float over=1;                      /* (a note above the mouth's first resonance carries it up, eased) */
        if (f==1 && F<hz*.98f) { over=F/(hz*.98f); F=hz*.98f; }
        float shut=c ? (f==0||(f==1&&front) ? c->low : f==1 ? c->mid : c->high) : 1;
        shut+=(1-shut)*(f>2?high:open);
        if (x) shut*=1+s2.lead*((f<2 ? f ? x->mid : x->low : x->high)-1);
        shut*=1-hum*(f==0?.2f:f==1?.86f:.93f);
        float r=fm_expf(-FM_PI*(A->b[f]+ee*(V->b[f]-A->b[f])+hz*(f!=1?0:ld.voice==VX_SWARA?.10f:.28f))/VX_SR);
        s2.a1[f]=2*r*fm_cosf(FM_TWO_PI*F/VX_SR);
        s2.a2[f]=-r*r;
        s2.goal[f]=(f&1?-1:1)*fm_expf(g*.1151293f)*(1-r*r)*.5f*shut*(A->level+ee*(V->level-A->level))*lift*over*(1+push)*(s2.o ? f<2?1.2f:.55f : 1);
    }
}

static float swara_sample(float hz)
{
    vo_t *v=&ld.vo;
    int breathing=s2.rest>0;
    if (!ld.on && ld.env<.00001f && !breathing) return 0;
    ld.env+=((ld.on?1.0f:0)-ld.env)*(ld.on?(s2.free && !s2.c?.0008f:.0015f)*sv.diction:s2.free?.00036f:.0010f);
    ld.brs+=(ld.br-ld.brs)*.0008f;
    if (!(v->cnt++&31)) swara_control(hz);
    if (v->ct<10*44100) v->ct++;
    s2.ph+=hz*(1+s2.pitch+s2.jit)*(1.0f/VX_SR);
    if (s2.ph>=1) {
        s2.ph-=1;
        s2.jit+=.35f*(0.002f*lrand(&s2.seed)-s2.jit);
        s2.shim=1+0.005f*lrand(&s2.seed);
    }
    float p=s2.ph*512, n=lrand(&s2.seed);
    int i=(int)p&511, k=(int)s2.row;
    p-=(float)(int)p;
    const int16_t *a=SINGER_FLOW[k], *b=SINGER_FLOW[k+1];
    float u=(float)a[i]+p*(float)(a[i+1]-a[i]), w=(float)b[i]+p*(float)(b[i+1]-b[i]);
    float x=(u+(s2.row-(float)k)*(w-u))*SINGER_UNIT*s2.shim+n*s2.breath*(s2.ph<.6f?1.3f:.5f);
    if (breathing) x=x*ld.env+n*s2.sip;
    float d=x-s2.x2, out=0;
    s2.x2=s2.x1, s2.x1=x;
    for (int f=0;f<S2_N;f++) {
        s2.g[f]+=.006f*(s2.goal[f]-s2.g[f]);
        float y=d+s2.a1[f]*s2.y[f][0]+s2.a2[f]*s2.y[f][1];
        s2.y[f][1]=s2.y[f][0];
        s2.y[f][0]=y=fm_flush(y);
        out+=s2.g[f]*y;
    }
    if (s2.burst>0) out+=s2.burst*bq_tick(&s2.noise,n);
    return out*(breathing?1:ld.env)*(.3f+.7f*ld.vel)*(.65f+.35f*ld.brs)*sv.level*s2.high;
}
