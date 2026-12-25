/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by voices.c. Practice owns the four concert delays while the
 * composer is stopped. The shruti reeds keep phase through pitch changes. */
typedef struct {
    int active, box, next, first;
    float phase[4], hz[4], amp[4], dc[4], edge[4], glow[4];
    float gap, pump, warmth, level, attack[4], sustain[4], bloom[4];
    bq_t gourd, table;
} drone_t;
static drone_t drone;

static void practice_reset(void)
{
    drone=(drone_t){0};
    pr_meter=(practice_meter_t){0};
    bq_bandpass(&drone.gourd,182,2.1f);
    bq_bandpass(&drone.table,735,1.65f);
}

static void practice_pluck(int s, float hz, float strength, const int16_t *v)
{
    ks_t *k=&tp[s];
    ks_tune(k,hz,.68f+.23f*drone_control(2),(s==3?11.f:8.f)*(1+.55f*drone_control(3)));
    /* Bidirectional displacement about zero. Limit carry-over on fast
     * repeats, so a long decay cannot build a DC bias in the delay. */
    int n=(int)(k->delay+.5f);
    float pos=.14f+.10f*drone_control(1), last=0;
    float vel=strength*(.14f+.0022f*v[PR_TOUCH]);
    k->jaw=(4.5f+4.f*drone_control(0))*130.f/hz;
    for (int i=0;i<n;i++) {
        int ix=(k->w+KS_LEN-n+i)&(KS_LEN-1);
        float x=(float)i/n;
        float tri=x<pos?x/pos:(1-x)/(1-pos);
        last+=.45f*(tri-.5f+.0012f*v[PR_NOISE]*frand()-last);
        k->buf[ix]=.4f*k->buf[ix]+vel*last;
    }
}

/* Oscillators share phase across partials. A quick charge and slower
 * discharge bring out successively lower groups of harmonics. In analog
 * mode this bank supplies the whole note, including the fundamental. */
static float partials(int s,float hz,int analog)
{
    float ph=drone.phase[s]+hz/VX_SR;
    drone.phase[s]=ph>=1?ph-1:ph;
    float a=fm_sin_turns(ph), c=2*fm_sin_turns(ph+.25f);
    float b=a*c, h3=b*c-a, h4=h3*c-b, h5=h4*c-h3, h6=h5*c-h4, h7=h6*c-h5;
    float jaw=.5f+.5f*drone_control(0), bright=.5f+.5f*drone_control(2);
    drone.attack[s]+=(drone.sustain[s]-drone.attack[s])*(.0017f-.0013f*drone_control(1));
    drone.sustain[s]*=1-(.000016f-.000009f*drone_control(3));
    drone.bloom[s]*=.999963f;
    float f=drone.bloom[s];
    float shine=(h4+.68f*h5)*(1-f)+(.74f*h6+.52f*h7)*f;
    float base=analog?.096f*(a+.48f*b+.24f*h3):.018f*(b+.6f*h3);
    return drone.attack[s]*(base+(.008f+.039f*jaw)*(.5f+bright)*shine);
}

static float box_reed(int i, float hz, float color)
{
    float p=drone.phase[i]+hz/VX_SR;
    drone.phase[i]=p>=1?p-1:p;
    float x=fm_sin_turns(p), c=fm_sin_turns(p+.25f);
    return x*(1+color*(.70f*c+.24f*(4*c*c-1)+.32f*c*(2*c*c-1)));
}

static float bridge_sample(int s,float x)
{
    /* The thread sets a grazing threshold. Radiate the changing
     * contact force, keeping its DC component out of the body. */
    float hit=fm_maxf(0,x-.012f+.01f*drone_control(0));
    float edge=hit-drone.edge[s];
    drone.edge[s]=hit;
    drone.dc[s]+=.002f*(x-drone.dc[s]);
    return x-drone.dc[s]+(3+2*drone_control(0))*edge;
}

static float body_sample(float mid,const int16_t *v)
{
    mid+=.011f*v[PR_BODY]*(bq_tick(&drone.gourd,mid)+.65f*bq_tick(&drone.table,mid));
    drone.warmth+=.11f*(mid-drone.warmth);
    mid+=v[PR_WARM]*.009f*(drone.warmth-mid);
    return mid;
}

void vx_practice(float *l,float *r,int n,int mode,const practice_t *p)
{
    const int16_t *v=p->v;
    int on=mode&PR_DRONE, box=v[PR_BOX]==1, analog=v[PR_BOX]==2;
    float sa=130.81278f*fm_exp2f((v[PR_PITCH]-5+v[PR_FINE]*.01f)/12);
    if (on && (!drone.active || v[PR_BOX]!=drone.box || drone.first!=v[PR_FIRST])) {
        if (v[PR_BOX]!=drone.box) {
            for (int i=0;i<4;i++) {
                drone.attack[i]=drone.sustain[i]=drone.glow[i]=0;
                tp[i].jaw=0;
            }
            drone.level=0;
            drone.warmth=0;
        }
        drone.next=v[PR_FIRST]==5?1:0;
        drone.gap=0;
        drone.first=v[PR_FIRST];
        drone.box=v[PR_BOX];
    }
    drone.active=on;
    if (!on && drone.level<.00001f) {
        for (int i=0;i<n;i++) l[i]=r[i]=0;
        return;
    }
    if (on && !box && drone.gap<=0) {
        int s=drone.next;
        float jitter=v[PR_VARY]*(analog?.00015f:.001f);
        if (!analog) practice_pluck(s,pr_hz(v,s,sa),1+2*jitter*frand(),v);
        drone.sustain[s]=.56f+.008f*v[PR_TOUCH];
        drone.bloom[s]=1;
        drone.glow[s]=1;
        pr_meter.string=s;
        drone.gap+=pr_gap(v,s)*(1+jitter*frand());
        drone.next=(s+1)%4;
        if (!drone.next && v[PR_FIRST]==5) drone.next=1;
    }
    if (on && !box) drone.gap-=n*v[PR_SPEED]/(60*VX_SR);
    for (int s=0;s<4;s++) {
        float hz=pr_hz(v,s,sa);
        if (box && s==2) hz*=1+.000022f*v[PR_BEAT];
        if (hz!=drone.hz[s] && !box && !analog && tp[s].jaw>0)
            ks_tune(&tp[s],hz,tp[s].a,(s==3?11.f:8.f)*(1+.55f*drone_control(3)));
        drone.hz[s]=hz;
    }
    for (int i=0;i<n;i++) {
        float mid=0,side=0;
        drone.pump+=.28f/VX_SR;
        if (drone.pump>=1) drone.pump-=1;
        float breath=box?1+.0017f*v[PR_PUMP]*fm_sin_turns(drone.pump):1;
        for (int s=0;s<4;s++) {
            float y;
            if (box) {
                y=box_reed(s,drone.hz[s],v[PR_REED]*.01f)*(.035f+.00065f*v[PR_AIR])*breath;
                drone.glow[s]=.5f+3*y;
            } else {
                float x=analog || !tp[s].jaw?0:ks_tick(&tp[s]);
                y=bridge_sample(s,x);
                y+=partials(s,drone.hz[s],analog);
                drone.glow[s]*=.99993f;
            }
            float target=(!s && v[PR_FIRST]==5)?0:.01f*v[PR_GAIN+s];
            drone.amp[s]+=.003f*(target-drone.amp[s]);
            y*=drone.amp[s];
            mid+=y;
            side+=TP_PAN[s]*y;
        }
        mid=body_sample(mid,v);
        side*=v[PR_WIDTH]*.018f;
        float a,b;
        hall(mid*.18f,&a,&b,1);
        drone.level+=.002f*((on?.01f*v[PR_LEVEL]:0)-drone.level);
        l[i]=drone.level*(mid-side+a*.01f*v[PR_SPACE]);
        r[i]=drone.level*(mid+side+b*.01f*v[PR_SPACE]);
    }
    for (int s=0;s<4;s++) pr_meter.ring[s]=drone.glow[s]*drone.amp[s];
}
