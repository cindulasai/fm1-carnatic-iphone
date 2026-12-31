/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by voices.c after the bow and plucked guitar. All leads share
 * the raga pitch path. The composer chooses which notes get new attacks. */
typedef struct {
    float p, transient, body, air, wind, contact;
} family_state_t;
static family_state_t family;
static struct { int style; float k[4]; } colour_bank[VX_NLEAD-VX_KEYS];

static void synth_tone(int ch, const float k[4]);
#define SY_OUT 1.0f                     /* as loud as the fusion keyboard, measured (tests/host/synth_test.c) */
static void family_tone(int v, int ch, const float t[4])
{
    static const float offset[][5][4] = {
        {{0},{.4f,.45f,-.1f,.3f},{-.25f,-.3f,.55f,.12f},{.68f,.25f,-.4f,-.62f},{-.5f,-.45f,.32f,.6f}},
        {{0},{-.2f,-.45f,-.3f,.5f},{.62f,.32f,.45f,-.25f},{-.4f,-.28f,-.5f,.22f},{.32f,.22f,.25f,.2f}},
        {{0},{.18f,.6f,-.2f,.4f},{-.56f,-.35f,.5f,.25f},{.7f,.28f,-.45f,-.1f},{-.27f,.21f,.21f,.55f}},
        {{0},{-.1f,-.38f,.68f,.42f},{.2f,.6f,-.48f,.32f},{-.5f,-.45f,.32f,-.2f},{.28f,.32f,.1f,.5f}},
        {{0},{-.2f,.1f,-1,0},{.15f,.1f,.8f,-.1f},{-.4f,-.5f,-.18f,-.3f},{.26f,.33f,.25f,.52f}},
        {{0},{-.4f,.25f,.15f,.45f},{.36f,.4f,.5f,-.2f},{-.35f,-.2f,.2f,-.45f},{.25f,-.25f,.2f,.32f}}
    };
    int j=v-VX_KEYS;
    float *k=colour_bank[j].k;
    if (v==VX_SYNTH) {
        colour_bank[j].style=ch;
        for (int i=0;i<4;i++) k[i]=fm_clampf(t[i],-1,1);
        synth_tone(ch,k);
        return;
    }
    colour_bank[j].style=ch;
    for (int i=0;i<4;i++) k[i]=knob_span(offset[v==VX_ELECTRIC ? VX_VIOLA-VX_KEYS : j][ch][i],t[i],1,-1,1);
    if (v==VX_VIOLA || v==VX_ELECTRIC) {
        /* (their bodies let more of the rosin through than the violin's: less of it, and none a hiss) */
        float rosin=v==VX_VIOLA ? (k[2]>0 ? .72f : .3f)*k[2]-.6f : k[2]>0 ? .33f*k[2] : k[2];
        float bow_t[4]={k[0],.68f*k[1]-.29f,rosin,.55f*k[3]+.34f};
        violin_tone(0,bow_t);
    } else if (v==VX_SLIDE)
        guitar_tone(4,k);
}

#include "bowls.h"
#include "piano.h"
#include "synth.h"

static float advance(float *phase,float hz)
{
    *phase+=hz*(1.0f/VX_SR);
    if (*phase>=1) *phase-=1;
    return fm_sin_turns(*phase);
}

static float family_sound(int v,float hz)
{
    int j=v-VX_KEYS;
    const float *k=colour_bank[j].k;
    family_state_t *s=&family;
    if (v==VX_JALA) return bowls_sound(hz,k);
    if (v==VX_KEYS) return piano_sound(hz,k);
    if (v==VX_SYNTH) {
        ld.env=fm_flush(ld.env+((ld.on ? 1.0f : 0.0f)-ld.env)*(ld.on ? .006f : .0011f));
        return SY_OUT*ld.env*ld.vel*synth_sound(hz);
    }
    if (v==VX_SLIDE) {
        float y=guitar(hz);
        s->body+=.21f*(y-s->body);
        return .84f*y+(.23f+.18f*k[1])*(y-s->body)+.31f*bq_tick(&ais.cone,y);
    }
    float up=v==VX_HARMONIUM ? .0011f+.0007f*k[0] :
             v==VX_FUSION ? .0023f-.0021f*k[0] : .003f+.0027f*k[0];
    float down=v==VX_FUSION ? .0014f-.0011f*k[3] : .0015f;
    ld.env=fm_flush(ld.env+((ld.on ? 1.0f : 0.0f)-ld.env)*(ld.on ? up : down));
    if (v==VX_VIOLA || v==VX_ELECTRIC) {
        if (!(lb.n&31)) violin_glide(&lb);
        float y=bow(&lb,hz,ld.env,ld.vel)*VN_OUT;
        if (v==VX_ELECTRIC) {
            /* Bridge pickup, soft preamp and a two-pole treble rolloff. */
            float edge=y-s->contact;
            s->contact+=.22f*edge;
            float drive=y+(.35f+.27f*k[1])*edge;
            s->air+=(.46f-.19f*k[3])*(drive-s->air);
            s->body+=.29f*(s->air-s->body);
            return .69f*fm_tanhf(1.9f*(.45f*s->air+.55f*s->body));
        }
        s->body+=.14f*(y-s->body);
        return .76f*y+(.48f+.22f*k[3])*s->body;
    }
    float x=advance(&s->p,hz);
    float level=ld.env*ld.vel;
    s->transient=fm_flush(s->transient*(v==VX_FUSION ? .9996f+.00029f*k[3] : .9996f));
    float twice=2*fm_sin_turns(s->p+.25f);
    float h2=twice*x,h3=twice*h2-x,h4=twice*h3-h2;
    if (v==VX_HARMONIUM) {
        /* Bellows pressure and air noise change independently of key pitch. */
        float swell=advance(&s->wind,1.15f);
        s->air+=.16f*(frand()-s->air);
        float reed=x+(.38f+.2f*k[1])*h3+.16f*h2+(.23f+.2f*k[2])*(h2+.38f*h4);
        return .272f*level*(1+.13f*k[0]+.036f*swell)*(reed+(.065f+.06f*k[3])*s->air);
    }
    int style=colour_bank[j].style;
    float index=(.39f+.3f*k[2])*(.65f+.7f*s->transient);
    float mod=style==1 ? h3 : style==2 ? x : h2;
    float wave=fm_sinf(FM_TWO_PI*s->p+index*mod);
    if (style==3) wave=.86f*x+.33f*h3+.15f*(twice*h4-h3);
    if (style==4) wave=x-.48f*h2+.27f*h3-.18f*h4;
    return .32f*level*(wave+(.23f+.19f*k[1])*h2+.28f*index*h4);
}
