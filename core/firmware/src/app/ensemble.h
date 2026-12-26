/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

/* A small listening model, updated by the display only. All intervals are
 * elapsed milliseconds. No callbacks into the composer or its random stream. */
enum { LEADER, DRUMMER, RIGHT_WING, DRONE_SEAT, POT, REAR_RIGHT, SEATS };
typedef struct {
    int pitch, lean, lift, look, tilt, smile, closed, brow, nod, salute;
    uint32_t blink, blink_gap, impulse;
    int strength, bow, direction;
    uint32_t glance;                      /* the next look aside */
    int16_t glance_for, savour;           /* its length; eyes closed for the music, ms left */
    int8_t aside;
} expression_t;

/* The players' own ways, in percent of the common one. No two answer a phrase alike. */
static const struct { uint8_t lively, slow, roam, savour; } temper[SEATS]={
    { 90,100, 60, 60},   /* the lead: inside the music */
    {130, 80,120, 10},   /* mridangam: quick, generous */
    { 95, 90, 35, 25},   /* violin or second reed: eyes on the lead */
    { 60,150, 50,100},   /* tanpura: calm, listens with the eyes closed */
    {120,115,150, 10},   /* ghatam: playful, looks about */
    {110, 70,100, 10}};  /* kanjira: young and eager */

static struct ensemble_state {
    expression_t actor[SEATS];
    const raga_t *raga;
    uint32_t last, rng, strikes, bows, hands[4], onset, beat_at, response, reply_start;
    int live, voice, wing, degree, sounding, count, run, held, back, beat, soloist;
    int exchange, player, listener, delay, depth, double_nod, admirer;
    int energy, kind, cue, grin_a, grin_b, src, line, keys;
    uint32_t cue_at, grin_at, land_at, you_at;
} show;
static unsigned away;                    /* 1 << a seat: nobody sits there */

static unsigned stage_choice(unsigned n)
{
    show.rng=1664525u*show.rng+1013904223u;
    return (show.rng>>8)%n;
}

/* Rise and settle, easing the two ends and pausing briefly at the apex. */
static int inflection(uint32_t age,int length,int amount)
{
    if (age>=(unsigned)length) return 0;
    int k=age*512/length;
    if (k>256) k=512-k;
    return (amount*k*k*(768-2*k)+(1<<23))>>24;
}

static int stage_direction(int from,int to)
{
    static const int seat[]={120,37,203,75,170,205};
    return (seat[to]>seat[from])-(seat[to]<seat[from]);
}

static void acknowledge(int player,uint32_t now)
{
    if (away>>player&1 || show.exchange || now-show.response<(unsigned)(5200-show.energy/64*12)) return;   /* (rarer while it is quiet) */
    show.exchange=1;
    show.player=player;
    int before=show.listener;
    show.listener=player==LEADER ? (stage_choice(2)?show.wing:DRUMMER) : LEADER;
    if (player==LEADER && show.listener==before && stage_choice(3)) show.listener=before==DRUMMER?show.wing:DRUMMER;
    static const uint8_t next[]={DRUMMER,RIGHT_WING,REAR_RIGHT,POT,DRONE_SEAT};
    for (int i=0;i<5 && away>>show.listener&1;i++)
        if (next[i]!=RIGHT_WING || show.wing==RIGHT_WING) show.listener=next[i];
    if (away>>show.listener&1) { show.exchange=0; return; }      /* (the lead is alone) */
    show.kind=(show.kind+1+stage_choice(3))%4;      /* nod, the side-to-side shake, eyes closed, a raised brow: never twice running */
    show.delay=(115+stage_choice(145))*temper[show.listener].slow/100;
    show.depth=2+stage_choice(3)+(show.energy>150*64);
    show.double_nod=stage_choice(3)==0;
    /* A quieter, delayed response from a third seat on some landings. */
    show.admirer=stage_choice(3)?(stage_choice(2)?DRONE_SEAT:POT):-1;
    if (show.admirer==player) show.admirer=DRONE_SEAT;
    if (show.admirer>=0 && away>>show.admirer&1) show.admirer=-1;
    show.response=now;
}

static void ensemble_step(const cm_status_t *s,const raga_t *g,int voice,int paired,int back,uint32_t now)
{
    if (!s->playing && !s->lead_src && !back && (!show.live || now-show.onset>3400)) {   /* (your line answered first) */
        show.live=show.exchange=0;
        return;
    }
    int active=s->swara>=0, degree=active?s->octave*g->n+s->swara:0;
    int beat=s->aksharas?s->akshara:-1;
    if (!show.live || show.voice!=voice || show.raga!=g || now-show.last>2200) {
        show=(struct ensemble_state){.live=1,.voice=voice,.wing=paired?RIGHT_WING:REAR_RIGHT,.raga=g,.last=now,.onset=now,
            .beat=-1,.soloist=-1,.energy=60*64,.response=now-3000u,.cue_at=now-9000u,.grin_at=now-9000u,.land_at=now-9000u,.you_at=now-9000u,.rng=now^s->ev_sum^(voice*997u)};
        for (int i=0;i<SEATS;i++) {
            show.actor[i].blink=now;
            show.actor[i].blink_gap=1200+stage_choice(3200);
            show.actor[i].glance=now+2500+stage_choice(6000);
        }
        for (int i=0;i<4;i++) show.hands[i]=s->hands[i];
    }
    uint32_t elapsed=now-show.last;
    show.last=now;
    if (show.exchange && now-show.response>1640) show.exchange=0;

    /* Handoffs, held jiva notes, a quick run settling on nyasa and a
     * return to samam are stronger evidence than a high note by itself. */
    int solo=s->solo==4?POT:s->solo==5?REAR_RIGHT:
             s->solo>=1 && s->solo<=7 && !active?DRUMMER:-1;
    if (solo!=show.soloist && show.soloist>=0) acknowledge(show.soloist,now);
    if (solo!=show.soloist && solo>=0 && show.soloist>=0) {     /* the drummers trade: a grin across the stage */
        show.grin_a=solo;
        show.grin_b=show.soloist;
        show.grin_at=now;
    }
    show.soloist=solo;
    if (show.line==3 && s->solo!=3) show.land_at=now;           /* the korvai lands: everybody with it */
    show.line=s->solo;
    /* The mood follows the concert: quiet alapana, warm kriti, swaras, the tani; quick runs warm it too. */
    static const uint8_t mood[]={90,60,125,115,175,165,120};
    int warm=s->closing?55:s->solo>=1 && s->solo<=7?225:mood[s->stage<7?s->stage:0]+(show.run>4?25:0);
    show.energy+=(warm*64-show.energy)*(int)(elapsed>200?200:elapsed)/6000;
    /* The player at the keys: they turn to you, and nod when the line has settled. */
    if (show.src==2 && s->lead_src!=2 && show.keys>=3) show.you_at=now;
    if (s->lead_src!=2) show.keys=0;
    show.src=s->lead_src;
    if (beat!=show.beat) {
        show.beat_at=now;
        if (beat==0 && show.beat>0 && show.count>=5 && (show.run>=3 || s->solo==3))
            acknowledge(LEADER,now);
        /* Before the cycle comes round: a look and a raised brow, not every time. */
        if (beat>0 && beat==s->aksharas-1 && show.energy>95*64 && stage_choice(5)<2) {
            show.cue=stage_choice(2)?DRUMMER:show.wing;
            if (!(away>>show.cue&1)) show.cue_at=now+(s->kalam?s->kalam:70)*2;
        }
        show.beat=beat;
    }
    if (back && !active && !show.back) {
        show.back=1;
        show.reply_start=now;
    }
    if (show.back && (!back || active)) {
        /* An accompanying bow can release just after the lead. A
         * 50 ms overlap is not a solo reply. */
        if (now-show.reply_start>=300) acknowledge(RIGHT_WING,now);
        show.back=0;
    }
    int onset=active && (!show.sounding || degree!=show.degree || s->strikes!=show.strikes);
    if (onset) {
        uint32_t gap=now-show.onset;
        show.run=show.sounding && gap<290 ? (show.run<10?show.run+1:10) : 0;
        show.onset=now;
        show.held=0;
        if (show.count<100) ++show.count;
        if (s->lead_src==2) ++show.keys;
        show.actor[LEADER].impulse=now;
        show.actor[LEADER].strength=s->stage==ST_ALAPANA?1:show.run>3?2:3;
        show.degree=degree;
        if (!show.sounding || show.strikes!=s->strikes) {
            expression_t *a=&show.actor[LEADER];
            a->direction=a->bow>0?-1:1;
        }
        show.strikes=s->strikes;
    }
    int jiva=active && raga_is_jiva(g,degree);
    int rest=active && raga_is_nyasa(g,degree);
    if (active && !show.held && now-show.onset>=(jiva?380u:540u)) {
        show.held=1;
        if (show.count>=4 && rest && show.run>=3) acknowledge(LEADER,now);
    }
    if (!active && show.sounding) {
        if (show.count>=3 && (show.held || show.run>=3 || raga_is_nyasa(g,show.degree)))
            acknowledge(LEADER,now);
        show.count=show.run=show.held=0;
    }
    show.sounding=active;
    for (int i=0;i<4;i++) {
        if (s->hands[i]!=show.hands[i]) {
            int who=i<2?DRUMMER:i==2?POT:REAR_RIGHT;
            show.actor[who].impulse=now;
            show.actor[who].strength=solo==who?4:i==1?3:2;
            show.hands[i]=s->hands[i];
        }
    }
    if (back && (s->acc_strikes!=show.bows || !show.actor[RIGHT_WING].direction)) {
        show.actor[RIGHT_WING].direction=show.actor[RIGHT_WING].bow>0?-1:1;
        show.bows=s->acc_strikes;
        show.actor[RIGHT_WING].impulse=now;
        show.actor[RIGHT_WING].strength=2;
    }

    int focus=solo>=0?solo:back && !active?RIGHT_WING:LEADER;
    for (int i=0;i<SEATS;i++) {
        expression_t *a=&show.actor[i];
        int lead=i==LEADER;
        uint32_t age=now-a->blink;
        a->closed=age>=a->blink_gap;
        if (age>=a->blink_gap+105) {
            a->blink=now;
            a->blink_gap=1950+stage_choice(3550);
            a->closed=0;
        }
        a->look=stage_direction(i,focus);
        a->smile=a->salute=a->brow=a->tilt=0;
        int ease=0;
        /* Eyes wander to a neighbour now and then, or close to listen. */
        if (now-a->glance<0x80000000u) {
            if (now-a->glance<(unsigned)a->glance_for) {
                if (a->savour) a->closed=1,a->smile=show.sounding;
                else a->look=a->aside;
            } else {
                a->savour=(int16_t)(solo<0 && stage_choice(130)<temper[i].savour);
                a->glance_for=(int16_t)(a->savour?1100+stage_choice(1700):420+stage_choice(520));
                a->aside=(int8_t)(stage_direction(i,focus)?0:stage_choice(2)?1:-1);
                a->glance=now+(3200+stage_choice(5200))*100/temper[i].roam;
            }
        }
        a->nod=inflection(now-a->impulse,lead?280:220,a->strength);
        if (beat>=0 && (beat==0 || i==DRUMMER || (lead && !active)))
            a->nod+=inflection(now-show.beat_at-i*19u,340,beat==0?2:1);
        /* When it is hot the small percussion rocks with the beat, each on its own side of it. */
        if (beat>=0 && show.energy>150*64 && (i==POT || i==REAR_RIGHT) && i!=focus)
            ease=(beat+i)&1?1:-1;
        int target=0;
        if (lead && active) {
            target=1-(s->melody_cents+150)/315;
            if (target < -3) target=-3;
            if (target > 2) target=2;
            a->brow=s->octave>0 || s->anya || jiva;
            a->tilt=jiva ? (degree%2?1:-1) : 0;
            if (s->stage==ST_TANAM || show.run>=4) a->nod+=inflection(now-show.onset,175,1);
            if (show.held && (jiva || rest || s->stage==ST_ALAPANA)) {
                a->closed|=now-show.onset<1460;
                a->smile=rest;
            }
        }
        if (!lead && solo<0 && s->lead_src==2) a->look=0,a->brow=now-show.onset<420;       /* (listening to you) */
        if (now-show.you_at>200u+i*90u && now-show.you_at<1300u+i*90u && show.you_at) {
            a->look=0;
            a->smile=1;
            a->nod+=inflection(now-show.you_at-200u-i*90u,520,3);
        }
        if (now-show.cue_at<620u && (i==show.cue || lead)) {
            a->look=stage_direction(i,lead?show.cue:LEADER);
            a->brow=1;
        }
        if (now-show.grin_at<1250u && (i==show.grin_a || i==show.grin_b)) {
            a->look=stage_direction(i,i==show.grin_a?show.grin_b:show.grin_a);
            a->smile=1;
            a->brow=now-show.grin_at<300u;
            if (i==show.grin_b) a->nod+=inflection(now-show.grin_at-240u,420,2);
        }
        if (s->solo==3 && !lead) a->brow|=beat>=0 && beat>=s->aksharas/2;                 /* the korvai: all watch */
        if (now-show.land_at<1500u) {
            a->smile=now-show.land_at>160u;
            a->nod+=inflection(now-show.land_at-i*23u,430,4);
        }
        if (show.exchange && (i==show.listener || i==show.player)) {
            int reply=i==show.player;
            int start=show.delay+(reply?555:0);
            uint32_t t=now-show.response;
            if (t>=(unsigned)start && t<(unsigned)start+770) {
                t-=start;
                a->look=stage_direction(i,reply?show.listener:show.player);
                a->tilt=a->look;
                a->smile=1;
                a->brow=t<240;
                a->nod=inflection(t,460,reply?3:show.depth);
                if (!reply && show.double_nod) a->nod+=inflection(t-400,330,2);
                a->closed|=t>145 && t<325;
                if (!reply && show.kind==1) {             /* the appreciative shake of the head */
                    a->nod=0;
                    ease=t<680?((t/125)&1?1:-1):0;
                } else if (!reply && show.kind==2) {
                    a->closed|=t>120 && t<640;
                    a->nod=inflection(t,720,2);
                } else if (!reply && show.kind==3) {
                    a->brow=t<560;
                    a->nod=inflection(t-300,360,2);
                }
                if (lead && !active && !reply) a->salute=inflection(t,740,22);
            }
        }
        if (show.exchange && i==show.admirer) {
            uint32_t t=now-show.response-show.delay-275;
            if (t<690) {
                a->smile=1;
                a->look=stage_direction(i,show.player);
                a->nod+=inflection(t,630,2);
                a->closed|=t>190 && t<420;
            }
        }
        /* Stroke direction changes at a new bow. Slurred notes carry
         * the stroke through, with a slower return on sustained notes. */
        if ((lead && active) || (i==RIGHT_WING && back)) {
            int speed=lead && show.run>=3?3:now-a->impulse<350?2:1;
            a->bow+=a->direction*(int)(elapsed>80?80:elapsed)*speed;
            if (a->bow>=540) a->bow=540,a->direction=-1;
            if (a->bow<=-540) a->bow=-540,a->direction=1;
        }
        /* Settle the shoulders over several display frames. */
        if (ease) a->tilt=ease;
        if (!lead || !active) a->nod=a->nod*temper[i].lively/100;
        int dt=elapsed>160?160:(int)elapsed;
        int sway=lead && active ? (degree>=g->n/2?2:-1) : a->look;
        if (a->smile) sway=3*a->look;
        if (lead) {
            int lift=active?15+s->melody_cents/85+inflection(now-show.onset,210,4):a->salute;
            if (lift<0) lift=0;
            if (lift>34) lift=34;
            a->lift+=(lift*32-a->lift)*dt/165;
        }
        a->lean+=(sway*32*(show.energy>170*64?170:show.energy/64)/170-a->lean)*dt/(190*temper[i].slow/100);
        a->pitch+=(target*32-a->pitch)*dt/165;
    }
}
