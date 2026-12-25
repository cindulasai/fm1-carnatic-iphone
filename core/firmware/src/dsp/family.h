/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by voices.c after the bow and plucked guitar. All leads share
 * the raga pitch path. The composer chooses which notes get new attacks. */
typedef struct {
    float p, ceramic, rim, transient, decay, body, air, wind, pair, upper, fifth, contact;
} family_state_t;
static family_state_t family;
static struct { int style; float k[4]; } colour_bank[VX_NLEAD-VX_KEYS];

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
    colour_bank[j].style=ch;
    for (int i=0;i<4;i++) k[i]=fm_clampf(offset[v==VX_ELECTRIC ? VX_VIOLA-VX_KEYS : j][ch][i]+t[i],-1,1);
    if (v==VX_VIOLA || v==VX_ELECTRIC) {
        float bow_t[4]={k[0],.68f*k[1]-.29f,k[2],.55f*k[3]+.34f};
        violin_tone(0,bow_t);
    } else if (v==VX_SLIDE)
        guitar_tone(4,k);
}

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
    s->transient=fm_flush(s->transient*(v==VX_JALA ? .995f : v==VX_FUSION ? .9996f+.00029f*k[3] : .9996f));
    if (v==VX_JALA) {
        /* Ceramic modes are inharmonic. Water loading shifts their ratios,
         * never the tuned fundamental. The stick dies before the rim. */
        s->decay=fm_flush(s->decay*(.999954f+.000032f*k[3]));
        float high=advance(&s->ceramic,hz*(2.71f-.12f*k[2]));
        float rim=advance(&s->rim,hz*(5.19f-.19f*k[2]));
        float ping=(.26f+.18f*k[1])*s->decay*s->decay*s->decay*s->decay*(high+.42f*rim);
        /* Two near-degenerate modes beat. Water motion bends the
         * secondary mode briefly while the primary stays in tune. */
        float twin=advance(&s->pair,hz*(1.003f+.001f*k[2])+s->transient*4);
        float glaze=advance(&s->upper,hz*(8.36f-.38f*k[2]));
        float click=s->transient*(.16f+.12f*k[0])*(frand()+rim+.55f*glaze);
        x=.84f*x+.16f*twin;
        ping+=.13f*s->decay*s->decay*(rim+.43f*glaze);
        return .43f*ld.vel*(s->decay*(ld.on ? 1 : ld.env)*(x+ping)+click);
    }
    float twice=2*fm_sin_turns(s->p+.25f);
    float h2=twice*x,h3=twice*h2-x,h4=twice*h3-h2;
    if (v==VX_HARMONIUM) {
        /* Bellows pressure and air noise change independently of key pitch. */
        float swell=advance(&s->wind,1.15f);
        s->air+=.16f*(frand()-s->air);
        float reed=x+(.38f+.2f*k[1])*h3+.16f*h2+(.23f+.2f*k[2])*(h2+.38f*h4);
        return .272f*level*(1+.13f*k[0]+.036f*swell)*(reed+(.065f+.06f*k[3])*s->air);
    }
    if (v==VX_KEYS) {
        /* Stiff-string expansion n*(1+B*(n*n-1)/2), B=.00032.
         * Detuned unisons survive the faster hammer and treble decay. */
        float unison=.56f*x+.23f*advance(&s->pair,hz*.9988f)+.21f*advance(&s->upper,hz*1.0016f);
        float a=advance(&s->ceramic,hz*2.00096f);
        float b=advance(&s->rim,hz*3.00384f);
        float c=advance(&s->fifth,hz*5.0192f);
        s->decay=fm_flush(s->decay*(.999979f+.000011f*k[3]));
        float d=s->decay, hammer=s->transient*(.65f+.35f*k[0])*ld.vel;
        float treble=(.39f+.24f*k[1])*(a+.49f*b+.31f*c*d);
        s->body+=.075f*(unison-s->body);
        float board=(.34f+.25f*k[2])*s->body;
        return .34f*level*d*(unison+board+d*d*treble+
                hammer*(.23f*h4+.17f*c+.065f*frand()*s->transient));
    }
    int style=colour_bank[j].style;
    float index=(.39f+.3f*k[2])*(.65f+.7f*s->transient);
    float mod=style==1 ? h3 : style==2 ? x : h2;
    float wave=fm_sinf(FM_TWO_PI*s->p+index*mod);
    if (style==3) wave=.86f*x+.33f*h3+.15f*(twice*h4-h3);
    if (style==4) wave=x-.48f*h2+.27f*h3-.18f*h4;
    return .32f*level*(wave+(.23f+.19f*k[1])*h2+.28f*index*h4);
}

/* A morsing occupies the optional fourth rhythm seat. Mouth opening sweeps
 * the balance of overtones above a tongue that stays at the selected Sa. */
static struct { int enabled; float env, p, mouth, close, loss; } morsing;
static void choose_morsing(int enabled)
{
    if (morsing.enabled != enabled) morsing.env=0;
    morsing.enabled=enabled;
}
static void morsing_stroke(int k,float vel)
{
    morsing.env=vel;
    morsing.p=0;
    morsing.mouth=k==VX_KJ_BEND ? .13f : k==VX_KJ_NAM ? .76f : .38f;
    morsing.close=k==VX_KJ_BEND ? .95f : .04f;
    morsing.loss=k==VX_KJ_KI ? .996f : k==VX_KJ_BASS ? .9995f : .9991f;
}
static float morsing_tick(void)
{
    if (morsing.env<.0001f) return 0;
    float x=advance(&morsing.p,sa_hz), z=2*fm_sin_turns(morsing.p+.25f);
    float a=x*z,b=a*z-x,c=b*z-a,d=c*z-b;
    morsing.mouth+=.00057f*(morsing.close-morsing.mouth);
    morsing.env*=morsing.loss;
    return .23f*morsing.env*(x+.6f*a+(1-morsing.mouth)*b+morsing.mouth*(d+.5f*c));
}
