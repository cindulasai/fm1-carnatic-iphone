/* SPDX-License-Identifier: GPL-3.0-only */
/* Original 240 x 185 stage. Included by cui.c, drawn in display time only. */
#include "../dsp/voices.h"
#include "ensemble.h"

enum {
    ink = RGB(30, 13, 32), hair = RGB(37, 19, 33), curl = RGB(71, 38, 47),
    bronze = RGB(174, 83, 29), gold = RGB(255, 180, 46), silk = RGB(255, 230, 135),
    ivory = RGB(255, 243, 208), sandal = RGB(211, 147, 95), wood = RGB(122, 43, 29),
    rose = RGB(222, 38, 82), plum = RGB(107, 17, 60), coral = RGB(255, 92, 76),
    teal = RGB(9, 163, 156), pine = RGB(6, 68, 87), mint = RGB(56, 230, 185),
    indigo = RGB(52, 36, 114), blue = RGB(65, 98, 210), sky = RGB(119, 188, 255),
    kumkum = RGB(184, 19, 39), saffron = RGB(255, 115, 23),
    white = RGB(255, 255, 255), cream = RGB(255, 222, 170)      /* text: white to read, gold its labels, cream the rest */
};

typedef struct { uint16_t dark, cloth, light; } costume_t;
static const costume_t peacock = {pine, teal, mint}, lotus = {plum, rose, coral},
    sapphire = {indigo, blue, sky}, turmeric = {bronze, saffron, gold},
    jasmine = {sandal, RGB(248,211,157), ivory}, violet = {RGB(77,26,109), RGB(144,59,181), RGB(225,132,253)};
typedef struct { uint16_t shade, skin, light; } complexion_t;
static const complexion_t honey = {RGB(141,57,32),RGB(228,126,66),RGB(255,177,103)},
    copper = {RGB(98,40,36),RGB(180,81,45),RGB(227,128,72)},
    amber = {RGB(123,48,39),RGB(205,101,57),RGB(251,149,86)};

static const complexion_t deep = {RGB(74,30,30),RGB(146,64,40),RGB(194,102,60)}, wheat = {RGB(160,84,50),RGB(238,152,92),RGB(255,200,138)};

/* Who sits there: every instrument has its own player, with a face to know him or her by. They are invented, from the looks
 * one meets at any kutcheri (jasmine, a tuft, vibhuti, a namam, glasses, a mane that shakes with the drum), and are nobody's portrait
 * (docs/KUTCHERI.md). */
enum { CROP, PARTED, BALD, LONG, CURLS, TUFT, MANE, SPIKES, QUIFF, ELDER,   JASMINE, BUN, PLAIT, BOB };      /* hair: the men's, the women's */
enum { BLACK, BROWN };                                                                 /* nobody is grey */
enum { THIN, CLEAN, THICK, BEARD };                                                    /* the men's lip and chin */
enum { VIBHUTI, NAMAM, TILAK, PLAIN, BINDI, POTTU };                                    /* forehead; POTTU: a large round one */
typedef struct { uint8_t hair, tress, lip, mark, glasses /* 2: dark ones, and headphones */, slim, stud; const complexion_t *skin; } look_t;
enum { TANPURA_=VX_NLEAD, MRIDANGAM_, GHATAM_, KANJIRA_, MORSING_, FIDDLER_, REED2_, OTTU_, TAVIL_, TAVIL2_, CYMBALS_, PEOPLE };
static const look_t people[PEOPLE]={
    [VX_VEENA]      ={JASMINE,BLACK, 0,    POTTU,  0,0,1,&honey},
    [VX_VIOLIN]     ={PLAIT,  BLACK, 0,    BINDI,  0,1,0,&wheat},
    [VX_FLUTE]      ={CURLS,  BLACK, CLEAN,TILAK,  0,1,0,&copper},
    [VX_GUITAR]     ={LONG,   BROWN, BEARD,PLAIN,  0,1,0,&honey},
    [VX_NADASWARAM] ={TUFT,   BLACK, THICK,VIBHUTI,0,0,1,&deep},
    [VX_VOCAL]      ={ELDER,  BLACK, THICK,NAMAM,  0,0,1,&honey},
    [VX_MANDOLIN]   ={SPIKES, BLACK, THIN, TILAK,  0,1,0,&honey},
    [VX_CHITRAVINA] ={BUN,    BLACK, 0,    BINDI,  1,1,0,&honey},
    [VX_SAX]        ={QUIFF,  BLACK, THICK,VIBHUTI,1,0,0,&copper},
    [VX_KEYS]       ={BOB,    BROWN, 0,    BINDI,  0,1,0,&wheat},
    [VX_VIOLA]      ={BUN,    BROWN, 0,    POTTU,  0,0,1,&wheat},
    [VX_SLIDE]      ={BALD,   BLACK, BEARD,TILAK,  0,0,0,&copper},
    [VX_JALA]       ={PLAIT,  BLACK, 0,    POTTU,  0,0,1,&copper},
    [VX_HARMONIUM]  ={PARTED, BLACK, THICK,VIBHUTI,1,0,0,&wheat},
    [VX_FUSION]     ={MANE,   BROWN, BEARD,PLAIN,  1,1,0,&deep},
    [VX_SWARA]      ={ELDER,  BLACK, THICK,NAMAM,  0,0,1,&honey},
    [VX_ELECTRIC]   ={BOB,    BLACK, 0,    PLAIN,  1,1,1,&honey},
    [VX_SWARA_WOMAN]={JASMINE,BLACK, 0,    BINDI,  0,1,1,&wheat},
    [VX_SWARA_GIRL] ={JASMINE,BLACK, 0,    BINDI,  0,0,0,&honey},
    [VX_SWARA_BOY]  ={CROP,   BLACK, CLEAN,VIBHUTI,0,0,0,&honey},
    [VX_SYNTH]      ={QUIFF,  BROWN, THIN, PLAIN,  2,1,0,&wheat},
    [TANPURA_]      ={BUN,    BLACK, 0,    BINDI,  0,0,0,&honey},
    [MRIDANGAM_]    ={MANE,   BLACK, THICK,VIBHUTI,0,0,0,&copper},
    [GHATAM_]       ={LONG,   BLACK, BEARD,TILAK,  0,0,0,&amber},
    [KANJIRA_]      ={SPIKES, BLACK, THIN, TILAK,  1,1,0,&amber},
    [MORSING_]      ={CURLS,  BROWN, CLEAN,NAMAM,  0,0,0,&amber},
    [FIDDLER_]      ={JASMINE,BLACK, 0,    BINDI,  1,1,0,&amber},
    [REED2_]        ={PARTED, BLACK, THIN, VIBHUTI,0,1,0,&amber},
    [OTTU_]         ={TUFT,   BLACK, CLEAN,VIBHUTI,0,0,0,&copper},
    [TAVIL_]        ={CURLS,  BLACK, BEARD,VIBHUTI,0,0,0,&copper},
    [TAVIL2_]       ={LONG,   BLACK, THICK,VIBHUTI,0,0,0,&honey},
    [CYMBALS_]      ={SPIKES, BLACK, CLEAN,TILAK,  0,0,0,&amber},
};
static complexion_t flesh;                     /* the lead's */
static int toss;                               /* how hard the next head's player has just struck, 0 to 7: loose hair flies */

/* Scale each player's geometry about a fixed point before drawing. Local
 * units are eighths so the instruments and hands share the same rounding. */
static struct { int scale, tall, dx, dy, shoulder, sway, dip, child; const expression_t *face; } pose;

static void perform(int seat,int y)
{
    const expression_t *a=&show.actor[seat];
    pose.face=show.live?a:0;
    pose.shoulder=y+10;
    pose.sway=pose.face?a->lean:0;
    pose.dip=pose.face?a->pitch+32*a->nod:0;
}

/* Upper body and instrument contact points move together. The lap
 * stays planted on the dais. */
static int shift_at(int amount,int y)
{
    int w=pose.shoulder+24-y;
    if (!amount || w<=0) return 0;
    return (amount*(w>24?24:w)+(amount<0?-384:384))/768;
}
static void place(int x, int y, int scale, int left, int down)
{
    pose.child=0; pose.face=0; pose.sway=pose.dip=0;
    pose.scale = pose.tall = scale;
    pose.dx = 4 + 8*left + x*(8-scale);
    pose.dy = 4 + 8*down + y*(8-scale);
}
/* the seat's height by itself: an adult's, not a child's, on a narrow lap */
static void grow(int y, int tall, int down)
{
    pose.tall = tall;
    pose.dy = 4 + 8*down + y*(8-tall);
}
static int art_x(int x,int y) { return ((pose.scale*x + pose.dx) >> 3)+shift_at(pose.sway,y); }
static int art_y(int y) { return ((pose.tall*y + pose.dy) >> 3)+shift_at(pose.dip,y); }
static void art_rect(int x,int y,int w,int h,uint16_t c)
{
    cv_rect(art_x(x,y),art_y(y),art_x(x+w,y)-art_x(x,y),art_y(y+h)-art_y(y),c);
}
static void art_dot(int x,int y,uint16_t c) { art_rect(x,y,1,1,c); }
static void art_line(int x,int y,int u,int v,uint16_t c)
{
    cv_line(art_x(x,y),art_y(y),art_x(u,v),art_y(v),c);
}

/* Filled ellipse in symmetric spans, no floating point or square roots. */
static void oval(int x, int y, int w, int h, uint16_t c)
{
    x=art_x(x,y);
    y=art_y(y);
    w=(w*pose.scale+4)/8;
    h=(h*pose.tall+4)/8;
    int a = 0;
    for (int b = h; b >= 0; b--) {
        while (a < w && (a+1)*(a+1)*h*h <= (h*h-b*b)*w*w)
            a++;
        cv_rect(x-a, y-b, 2*a+1, 1, c);
        if (b)
            cv_rect(x-a, y+b, 2*a+1, 1, c);
    }
}

static void stroke(int x, int y, int u, int v, int r, uint16_t c)
{
    int steep = (x-u)*(x-u) < (y-v)*(y-v);
    x=art_x(x,y); y=art_y(y); u=art_x(u,v); v=art_y(v);
    r=(r*pose.scale+4)/8;
    for (int i = -r; i <= r; i++)
        cv_line(x + steep*i, y + !steep*i, u + steep*i, v + !steep*i, c);
}

static void flower(int x, int y, uint16_t c)
{
    art_rect(x-1,y-2,3,5,c);
    art_rect(x-2,y-1,5,3,c);
    art_dot(x,y,bronze);
}

/* AUTO's stage and the single parts' (0), CONCERT's (1), CONCERT RTP's (2): told apart at a glance. */
static int occasion;
/* A concert's players who change (docs/PLAYERS.md): each new lead in a silk not worn by the last six, and with a new raga
 * the others change too. Within a raga only the lead does. The player's own opens and closes in the usual dress. */
static struct { int leads, ragas, voice, raga, moved; uint8_t worn[VX_NLEAD]; } garb;      /* worn: in this raga, the lead's silk + 1 */
static void garb_step(const cm_status_t *st,int v)
{
    int raga=cm_now(CP_RAGA);
    if (!occasion || !st->playing || st->closing==2 || st->form==6 || !st->item) memset(&garb,0,sizeof garb);
    else {
        if (raga!=garb.raga) {
            memset(garb.worn,0,sizeof garb.worn);
            garb.ragas+=garb.moved || v!=garb.voice, garb.moved=0;
        } else if (v!=garb.voice) garb.moved=1;
        if (v!=garb.voice && !garb.worn[v]) garb.worn[v]=(uint8_t)(1+garb.leads++%7);
        else if (garb.leads && !garb.worn[v]) garb.worn[v]=(uint8_t)(1+(garb.leads-1)%7);      /* (the raga changed, not the lead) */
    }
    garb.voice=v, garb.raga=raga;
}
static costume_t dressed(costume_t c,int woman,int lead)   /* the concerts': Kanchipuram silk with a border in contrast, or a cream
                                                    * veshti and angavastram, both with zari */
{
    static const costume_t silks[][3]={
        {{RGB(128,16,44),RGB(226,148,26),RGB(255,196,72)}, {RGB(128,16,44),RGB(22,80,168),RGB(96,164,240)},
         {RGB(150,84,14),RGB(190,24,58),RGB(240,84,84)}},
        {{RGB(134,18,48),RGB(24,142,84),RGB(82,206,128)}, {RGB(8,84,70),RGB(232,112,30),RGB(255,172,66)},
         {RGB(8,82,64),RGB(206,30,76),RGB(255,98,112)}}};
    static const costume_t guest[]={       /* the border, the silk, its light: none the curtain's or the carpet's own */
        {RGB(14,40,104),RGB(34,96,196),RGB(110,176,248)}, {RGB(120,14,60),RGB(228,66,128),RGB(255,142,182)},
        {RGB(8,78,82),RGB(22,150,160),RGB(96,222,218)}, {RGB(132,30,20),RGB(238,112,28),RGB(255,178,82)},
        {RGB(96,60,10),RGB(214,178,30),RGB(255,232,110)}, {RGB(60,66,78),RGB(150,164,184),RGB(222,232,240)},
        {RGB(112,20,30),RGB(250,222,176),RGB(255,244,220)}};
    static const costume_t veshti[]={      /* the men beside: cream, then a tint for each raga */
        {sandal,RGB(248,211,157),ivory}, {RGB(120,140,170),RGB(182,204,230),RGB(226,238,250)},
        {RGB(176,120,50),RGB(244,196,104),RGB(255,228,160)}, {RGB(170,104,112),RGB(238,178,176),RGB(255,218,212)}};
    if (!occasion) return c;
    if (lead && garb.leads && garb.worn[garb.voice]) return guest[garb.worn[garb.voice]-1];
    if (!woman) return veshti[lead ? 0 : garb.ragas%4];
    return silks[occasion-1][((c.cloth==peacock.cloth || c.cloth==violet.cloth ? 0 : c.cloth==lotus.cloth || c.cloth==turmeric.cloth ? 1 : 2)+garb.ragas)%3];
}
static void backdrop(int time)
{
    /* Pleated velvet, a silk valance, flower swags, brass lamps and a woven dais. */
    static const uint16_t fold[][7] = {
        {RGB(49,10,42),RGB(70,13,46),RGB(90,17,49),RGB(109,22,51),RGB(123,27,53),RGB(95,18,45),RGB(63,11,38)},
        {RGB(6,32,26),RGB(8,46,34),RGB(10,60,42),RGB(14,75,50),RGB(20,88,56),RGB(12,65,44),RGB(7,39,30)},
        {RGB(36,12,48),RGB(50,17,64),RGB(66,23,82),RGB(82,30,98),RGB(96,37,111),RGB(70,25,86),RGB(43,14,56)}
    };
    static const uint16_t ground[][6] = {  /* the riser, its cloth, the carpet's border, the carpet, its line, the front */
        {RGB(82,22,53),RGB(133,35,62),RGB(80,19,47),RGB(145,36,51),RGB(190,60,45),RGB(62,23,60)},
        {RGB(12,58,40),RGB(22,92,60),RGB(12,62,42),RGB(140,32,40),RGB(214,140,46),RGB(12,50,38)},
        {RGB(60,22,72),RGB(98,38,108),RGB(64,22,76),RGB(132,28,52),RGB(214,140,46),RGB(52,18,62)}
    };
    const uint16_t *floor=ground[occasion];
    /* Keep the silhouettes clear against cool curtains and warm wood. */
    static const uint16_t fabric[][3] = {
        {0}, {RGB(39,26,24),RGB(73,42,35),RGB(88,52,37)},
        {RGB(25,16,54),RGB(52,28,81),RGB(76,33,110)},
        {RGB(63,22,14),RGB(100,42,18),RGB(137,63,21)},
        {RGB(17,37,61),RGB(22,66,82),RGB(32,84,90)},
        {RGB(17,20,32),RGB(32,34,56),RGB(49,50,77)}
    };
    int hall=cm_hall();
    for (int i=0; i<80; i++)
        cv_rect(3*i,0,3,90,hall ? fabric[hall][i%5<3 ? i%5 : 4-i%5] : fold[occasion][i%7]);
    if (hall==4) {
        oval(185,23,11,11,silk);
        oval(181,20,10,10,fabric[4][1]);
        for (int i=0;i<25;i++) cv_pset((i*83)%240,8+(i*31)%49,ivory);
    }
    /* Rear riser: the musicians sit behind the front carpet, above its edge. */
    cv_rect(0,72,240,55,floor[0]);
    cv_rect(10,76,220,16,floor[1]);
    cv_rect(9,92,222,1,gold);
    cv_rect(9,94,222,2,bronze);
    for (int i=12;i<230;i+=8)
        cv_rect(i,97,4,2,sandal);
    cv_rect(0,101,240,93,floor[2]);
    cv_rect(0,104,240,3,bronze);
    for (int i=8;occasion && i<232;i+=8)      /* the temple border of the silks */
        for (int j=0;j<4;j++) cv_rect(i+3-j,109+j,2*j+1,1,gold);
    cv_rect(0,116,240,60,floor[3]);
    cv_rect(0,119,240,2,floor[4]);
    cv_rect(0,172,240,1,bronze);
    cv_rect(0,173,240,1,gold);
    cv_rect(0,174,240,20,floor[5]);
    cv_rect(0,184,240,1,bronze);
    for (int side=0; side<2; side++) {
        int x = side ? 232 : 7;
        cv_rect(x-6,0,13,113,wood);
        cv_rect(x-4,0,8,113,bronze);
        cv_rect(x-3,0,2,113,gold);
        for (int k=0;k<2;k++) {
            int y = k ? 100 : 8;
            for (int j=0;j<4;j++) {
                cv_rect(x-9+j,y+3*j,19-2*j,3,bronze);
                cv_rect(x-9+j,y+3*j,19-2*j,1,j&1 ? gold : silk);
            }
        }
        x = side ? 222 : 18;
        cv_line(x,0,x,33,bronze);
        for (int j=3;j<33;j+=5)
            cv_rect(x-1,j,3,2,gold);
        oval(x,37,9,3,bronze);
        cv_rect(x-8,35,17,2,gold);
        cv_rect(x-5,36,9,1,silk);
        oval(x,41,2,2,gold);
        for (int i=-1;i<=1;i++) {
            int t=(time/85+i+side*2)&3;
            oval(x+i*6,32,2,3,saffron);
            cv_line(x+i*6,33,x+i*6+t-1,28-t,silk);
        }
    }
    for (int x=0;x<240;x+=3) {
        int u=x%60-30, y=13-u*u/76;
        flower(x,y+2,(x/6)%4==1 ? rose : saffron);
        flower(x,y,(x/6)%4==1 ? coral : gold);
        if (!(x%6))
            cv_line(x,y+5,x+1,y+8,teal);
    }
    cv_rect(0,0,240,2,gold);
    /* Paired woven lotuses at the edge of the carpet. */
    for (int x=12;x<240;x+=24) {
        cv_line(x-4,162,x,159,bronze);
        cv_line(x,159,x+4,162,bronze);
        cv_pset(x,162,sandal);
    }
}

/* Phase from a fresh event: the hand contacts the instrument, rebounds and settles. */
typedef struct { uint32_t count, at; } gesture_t;
static int gesture(gesture_t *g, uint32_t count, uint32_t now)
{
    if (g->count != count) {
        g->count=count;
        g->at=now;
    }
    uint32_t age=now-g->at;
    return count && age<210 ? 7-(int)(age/30) : 0;
}
static int wave(int t, int period, int height)
{
    int k=t%period;
    if (2*k>period)
        k=period-k;
    return (4*k*height+period/2)/period-height;
}

static void hand(int x,int y,complexion_t f)
{
    oval(x,y,3,3,f.shade);
    oval(x,y-1,3,2,f.light);
    art_line(x-2,y,x+1,y,f.skin);
}
static void arm(int x,int y,int ex,int ey,int px,int py,complexion_t f)
{
    stroke(x,y,ex,ey,3,f.shade);
    stroke(x,y,ex,ey-1,2,f.skin);
    oval(ex,ey,3,3,f.skin);
    stroke(ex,ey,px,py,3,f.shade);
    stroke(ex,ey-1,px,py-1,2,f.light);
    oval((ex+px*3)/4,(ey+py*3)/4,2,2,gold);
    hand(px,py,f);
}

/* A seated figure. The origin is at the centre of the face. The large lead
 * has a longer torso, bent knees and a second layer of pleats. */
static const costume_t denim = {RGB(16,24,44),RGB(38,54,88),RGB(74,98,142)};
static int modern;                             /* the synth's player: a jacket over a light shirt, in every occasion */
static void seated(int x,int y,int size,int woman,costume_t c,complexion_t f)
{
    c=modern ? denim : dressed(c,woman,size==3);
    int h=18+size*10, w=10+size*4, k=y+h+9;
    oval(x,k+6,w+9,6,RGB(60,14,36));
    if (size==3) {
        oval(x,k+8,41,9,ink);
        oval(x,k+6,40,8,c.dark);
        oval(x,k+4,38,7,c.cloth);
        for (int i=-24;i<=24;i+=6)
            art_line(x+i,k+3,x+i*4/3,k+10,c.dark);
        art_line(x-21,k+12,x+22,k+12,gold);
    }
    oval(x,k,w+8,7,c.dark);
    for (int s=-1;s<=1;s+=2) {
        int a=x+s*(w+1);
        oval(a,k-2,w-3,7,c.cloth);
        oval(a,k-4,w-5,4,c.light);
        stroke(a,k-3,x-s*5,k+3,4,c.cloth);
        art_line(a,k-1,x-s*6,k+5,c.dark);
        art_line(a,k+1,x-s*5,k+6,gold);
    }
    oval(x,y+13,w,7,c.cloth);
    art_rect(x-w+2,y+14,2*w-3,h-10,c.dark);
    art_rect(x-w+3,y+13,w+3,h-9,c.cloth);
    if (size==3) {
        for (int i=0;i<3;i++) {
            art_line(x-w+3+i*4,y+23,x-w+7+i*4,y+h,c.dark);
            art_line(x+w-3-i*3,y+23,x+w-6-i*3,y+h,c.cloth);
        }
        for (int j=0;j<3;j++) {
            art_rect(x-12,y+25+j*7,2,2,gold);
            art_rect(x+12,y+25+j*7,2,2,gold);
        }
    }
    art_rect(x-3,y+5,7,8,f.shade);
    oval(x,y+12,4,3,f.skin);
    if (woman) {
        stroke(x+w-4,y+10,x-w+4,k-2,5,c.light);
        stroke(x+w-3,y+10,x-w+5,k-2,4,c.dark);
        stroke(x+w-5,y+10,x-w+3,k-2,1,gold);
        art_line(x+w-6,y+10,x-w+2,k-2,silk);
        for (int j=0;j<3;j++)
            art_line(x-1+j*3,k-4,x+j*5,k+3,c.dark);
    } else if (modern) {
        art_rect(x-6,y+12,13,h-8,ivory);
        art_rect(x-1,y+22,3,3,coral);
        for (int s=-1;s<=1;s+=2) {
            stroke(x+s*(w-9),y+10,x+s*7,k-3,3,c.dark);
            stroke(x+s*(w-8),y+10,x+s*6,y+20,2,c.light);
        }
    } else {
        for (int s=-1;s<=1;s+=2) {
            stroke(x+s*(w-6),y+10,x+s*(w-3),k-3,2,ivory);
            art_line(x+s*(w-5),y+10,x+s*(w-2),k-3,gold);
        }
        art_rect(x-1,y+15,2,h-12,c.light);
    }
    for (int j=-6;j<=6;j++)
        art_dot(x+j,y+18-j*j/7,gold);
    art_rect(x-1,y+17,3,3,silk);
    if (size==3) {
        for (int j=-9;j<=9;j++) {
            art_dot(x+j,y+23-j*j/9,gold);
            if (!(j%3))
                art_dot(x+j,y+24-j*j/9,silk);
        }
        flower(x,y+25,gold);
        art_dot(x,y+25,rose);
    }
}

static void face(int x,int y,int r,int woman,int look,int blink,int mouth,int who,complexion_t f)
{
    const expression_t *a=pose.face;
    const look_t *k=&people[who];
    const uint16_t tress=k->tress==BROWN?RGB(62,30,28):hair, sheen=k->tress==BROWN?RGB(122,66,46):RGB(92,54,66);
    int happy=a && a->smile, q=(r+2)/4, j=r-1-(k->slim?(r+4)/10:0);          /* q: 2 for the small, 5 for the lead */
    if (a) {
        x+=a->tilt;
        look=a->look;
        blink=a->closed;
    }
    if (woman && k->hair==JASMINE) {
        oval(x-r+1,y-5,6,7,tress);
        for (int i=0;i<5;i++)
            flower(x-r-1+i/2,y-10+i*3,i==1 ? rose : ivory);
    }
    if (pose.child && woman) {
        for (int i=-1;i<=1;i+=2) {
            oval(x+i*r,y-6,5,6,tress);
            flower(x+i*r,y-9,rose);
        }
    }
    if (k->hair==BUN) {
        oval(x+q,y-r-q,q+2,q+1,tress);
        art_line(x+q-2,y-r-2*q+2,x+q+2,y-r-2*q+1,sheen);
        for (int i=-1;i<=1;i++) art_dot(x+q+i*(q-1),y-r-q+1,ivory);
    }
    if (k->hair==TUFT) oval(x-q,y-r-q/2,q+1,q,tress);
    if (k->hair==LONG || k->hair==BOB)
        for (int i=-1;i<=1;i+=2)
            oval(x+i*(r-1),y+(k->hair==LONG?q+1:2),q+1,k->hair==LONG?r-1:r-2,tress);
    if (k->hair==MANE) {                       /* raised, bushy and down to the shoulders */
        oval(x,y-q,r+q,r+q,tress);
        for (int i=0;i<15;i++) {
            static const int8_t cx[15]={-10,-13,-14,-14,-12,-9,-5,0,5,9,12,14,14,13,10}, cy[15]={13,8,2,-4,-10,-14,-17,-18,-17,-14,-10,-4,2,8,13};
            int u=x+cx[i]*(r+toss/3)/10, v=y+cy[i]*r/10-(i&1?toss/2:toss/4);
            oval(u,v,q+(i&1),q+1,tress);
            art_line(u-q/2,v-q/2,u+q/2,v-q/2-1,sheen);
        }
    }
    if (k->hair==SPIKES)
        for (int i=-3;i<=3;i++) {
            int u=x+i*r/3, v=y-r+i*i/2;
            stroke(u,v+2,u+i*q/3,v-q-2+(i&1)-toss/4,q>2?3:2,tress);
            art_line(u,v,u+i*q/3,v-q-1+(i&1)-toss/4,sheen);
        }
    if (k->hair==QUIFF)
        for (int i=0;i<4;i++) {
            oval(x-r/2+i*r/3,y-r-1-i*q/3,q+1,q+(i>1),tress);
            art_line(x-r/2+i*r/3-q/2,y-r-2-i*q/3,x-r/2+i*r/3+q/2,y-r-3-i*q/3,sheen);
        }
    if (k->hair==CURLS)
        for (int i=0;i<9;i++) {
            static const int8_t cx[9]={-8,-9,-7,-4,0,4,7,9,8}, cy[9]={2,-2,-6,-9,-10,-9,-6,-2,2};
            int u=x+cx[i]*(r+1)/9, v=y+cy[i]*(r+1)/9;
            oval(u,v,q+1,q+1,tress);
            art_line(u-q/2,v-q/2,u+q/2,v-q/2-1,sheen);
        }
    if (k->hair==BALD) {
        oval(x,y-2,r,r+1,f.skin);
        for (int i=-1;i<=1;i+=2) oval(x+i*(r-1),y-1,q,q+3,tress);
    } else oval(x,y-2,r+1,r+2,tress);
    if (!woman && k->hair==CROP)
        for (int i=-2;i<=2;i++)
            oval(x+i*(r-1)/3,y-r-1+(i*i)/2,3,3,tress);
    for (int s=-1;s<=1;s+=2) {
        oval(x+s*r,y+1,2,3,f.skin);
        if (woman) {
            art_rect(x+s*r-1,y+3,2,4,gold);
            oval(x+s*r,y+7,2,1,silk);
        } else if (k->stud) art_dot(x+s*r,y+4,silk);
    }
    oval(x,y+2,j,r,f.shade);
    oval(x+look,y+1,j-1,r,f.skin);
    oval(x+look+1,y,j-2,r-2,f.light);
    if (k->hair==BALD) {
        oval(x+look,y-r/2,j-2,r/2+1,f.light);
        art_line(x+q,y-r+1,x+2*q,y-r+2,ivory);
    } else if (k->hair==ELDER) {               /* about fifty: combed back from high temples, and the lines of the years */
        oval(x,y-r,r/2+1,q-1,tress);
        for (int i=-1;i<=1;i+=2) {
            oval(x+i*(r-2),y-r/2+1,q-1,q+2,tress);
            oval(x+i*r,y+q,q-1,q+1,tress);
            art_line(x+i*3,y-r-2,x+i*(r-4),y-r+1,sheen);
            art_line(x+look+i*(q+3),y+4,x+look+i*(q+4),y+8,f.skin);
            art_line(x+look+i*(q+2),y+5,x+look+i*(q+3),y+9,f.shade);
            art_rect(x+look+i*(r/2)-2,y+4,4,1,f.skin);
        }
        art_rect(x+look-q-2,y-r+5,q,1,f.skin);
        art_rect(x+look+3,y-r+5,q,1,f.skin);
    } else if (k->hair==TUFT) {                /* the forehead shaved high */
        for (int i=-1;i<=1;i+=2) oval(x+i*(r-2),y-r/2,q-1,q+1,tress);
        art_line(x-r+3,y-r,x,y-r-1,sheen);
    } else if (k->hair==PARTED) {              /* combed across from one side */
        oval(x-q,y-r+2,r-q,q,tress);
        oval(x-r+2,y-r/2,q-1,q+1,tress);
        oval(x+r/2,y-r+2,r/2,3,tress);
        oval(x+r-2,y-r/2,q-1,q+1,tress);
        art_line(x-r+q,y-r,x+q,y-r-1,sheen);
        art_line(x-r+q+1,y-r+2,x+q-1,y-r+1,sheen);
    } else if (k->hair==BOB) {                 /* a fringe */
        oval(x,y-r+2,r-1,q,tress);
        art_line(x-r+3,y-r,x+2,y-r-1,sheen);
    } else {
        if (k->hair==MANE) for (int i=-1;i<=1;i++) oval(x+i*(r/2),y-r+2+(i&1),q+1,q,tress);
        oval(x-2,y-r+1,r-1,3,tress);
        oval(x+r/2,y-r+2,r/2,3,tress);
        art_line(x-r+3,y-r,x,y-r-2,sheen);
    }
    if (pose.child && !woman)
        for (int i=0;i<4;i++) oval(x-7+3*i,y-r+4-i,3,3,tress);
    if (k->hair==PLAIT)                        /* over the shoulder, flowers in it */
        for (int i=0;i<4;i++) {
            oval(x+r+(i&1),y+q+2+i*(q+1),q,q,tress);
            art_dot(x+r+(i&1),y+q+2+i*(q+1),i&1?ivory:rose);
        }
    if (woman) {
        if (k->hair!=BOB) art_line(x,y-r-2,x,y-r+2,k->hair==JASMINE?gold:sheen);
        if (r>=12 && k->hair==JASMINE) {
            flower(x,y-r+3,gold);
            for (int i=0;i<3;i++)
                flower(x-r-2,y+4+i*4,i==1 ? gold : ivory);
        }
        if (k->stud) art_dot(x+look+2,y+4,ivory);
    }
    if (k->mark==POTTU) oval(x+look,y-q-1,q>2?2:1,q>2?2:1,kumkum);
    else if (k->mark==BINDI) art_rect(x+look-1,y-4,q>2?3:2,2,kumkum);
    else if (k->mark==TILAK) {
        art_rect(x+look-1,y-q-3,q>2?3:2,q,sandal);
        art_dot(x+look,y-4,kumkum);
    } else if (k->mark==NAMAM) {
        for (int i=-1;i<=1;i+=2) art_line(x+look+2*i,y-q-4,x+look+i,y-3,ivory);
        art_line(x+look,y-q-4,x+look,y-4,kumkum);
    } else if (k->mark==VIBHUTI) {
        for (int i=0;i<(q>2?3:1);i++) art_rect(x+look-q,y-4-2*i,2*q+1,1,ivory);
        art_dot(x+look,y-3,kumkum);
    }
    if (!woman && !pose.child && k->lip==BEARD) {
        for (int i=-1;i<=1;i+=2) oval(x+look+i*(j-q),y+r/2,q-1,q+1,tress);
        oval(x+look,y+r-q+1,j-q+1,q+1,tress);
    }
    /* Round once at the bridge of the nose. Both lids and both pupils
     * share the same baseline, including during a lean or a blink. */
    int mid=art_x(x+look,y), h=art_y(y+1);
    int d=(r*pose.scale+9)/21, w=d>=7?4:d>=5?3:d>=3?2:1;
    for (int side=-1;side<=1;side+=2) {
        int eye=mid+side*d, brow=h-w-1-(a?a->brow:0);
        cv_rect(eye-w,brow,2*w+1,k->lip==THICK?2:1,tress);
        cv_rect(eye+side*w,brow+1,1,1,sheen);
        if (blink) {
            cv_rect(eye-w,h+1,2*w+1,1,hair);
            cv_rect(eye+side*w,h,1,1,curl);
        } else {
            cv_rect(eye-w,h,2*w+1,1,hair);
            cv_rect(eye-w+1,h+1,2*w-1,w,ivory);
            int pupil=eye+(w>1?look:0);
            cv_rect(pupil-w/2,h,w,w,ink);
            cv_rect(pupil-(w-1)/2,h+w,w>2?w-1:1,1,ink);
            if (w>=3) cv_rect(pupil,h+1,1,1,ivory);
            if (woman) cv_rect(eye+side*(w+1),h-1,1,1,hair);
        }
        if (k->glasses==2) {                   /* a glint across each lens */
            cv_rect(eye-w-1,h-1,2*w+3,w+3,ink);
            cv_rect(eye-w,h+w+2,2*w+1,1,ink);
            cv_rect(eye-w,h,2,1,sky);
            cv_rect(eye-w+1,h+1,2,1,sapphire.cloth);
        } else if (k->glasses) {
            const uint16_t rim=woman?plum:ink;
            cv_rect(eye-w-1,h-1,2*w+3,1,rim);
            cv_rect(eye-w-1,h+w+2,2*w+3,1,rim);
            cv_rect(eye-w-2,h,1,w+2,rim);
            cv_rect(eye+w+2,h,1,w+2,rim);
        }
    }
    if (k->glasses && d>w+2) cv_rect(mid-(d-w-2),h,2*(d-w-2)+1,1,woman?plum:ink);
    if (k->glasses==2)
        for (int s=-1;s<=1;s+=2) {             /* the headphones: a band over the hair, a cup on each ear */
            stroke(x+s*(r+1),y-2,x+s*(r-2),y-r-1,2,ink);
            stroke(x+s*(r-2),y-r-1,x+s*(r/3),y-r-q-1,2,ink);
            stroke(x+s*(r/3),y-r-q-1,x,y-r-q-1,2,ink);
            oval(x+s*(r+1),y+2,q,q+2,ink);
            oval(x+s*(r+2),y+2,q-2,q,coral);
            art_dot(x+s*(r+2),y+1,silk);
        }
    art_line(x+look,y+2,x+look-1,y+4,f.skin);
    if (!woman && !pose.child && k->lip!=CLEAN) {
        int thick=k->lip==THICK;
        art_rect(x+look-(thick?q+1:3),y+5-(thick && q>2),2*(thick?q+1:3)+1,thick && q>2?2:1,tress);
        for (int i=-1;i<=1;i+=2) art_dot(x+look+i*(thick?q+2:4),y+6,tress);
    }
    if (happy && !mouth) {
        int w=r>=10?4:3;
        art_line(x+look-w,y+5,x+look-2,y+7,kumkum);
        art_line(x+look+w,y+5,x+look+2,y+7,kumkum);
        art_rect(x+look-2,y+7,5,1,kumkum);
        art_rect(x+look-2,y+6,5,1,ivory);
    } else art_rect(x+look-2,y+6,5,1+mouth,mouth ? ink : kumkum);
    if (mouth>1)
        art_rect(x+look-1,y+6,3,1,ivory);
}

static void drone_player(const cm_status_t *st,int t)
{
    int x=75,y=36, string=0;
    seated(x,y,0,1,sapphire,honey);
    face(x,y+(pose.face?0:wave(t,2300,1)),8,1,1,t%2850>2740,0,TANPURA_,honey);
    oval(56,64,15,11,ink);
    oval(56,63,14,10,wood);
    oval(56,61,11,7,bronze);
    art_rect(50,6,13,55,wood);
    art_rect(51,7,11,52,bronze);
    for (int j=0;j<4;j++) {
        int a=52+3*j;
        art_rect(j&1 ? 62 : 46,6+j*3,5,2,gold);
        if (st->tanpura[j]>st->tanpura[string])
            string=j;
        for (int i=0;i<48;i++) {
            float level=st->tanpura[j];
            int bend=level>0.04f && i>6 && i<42 ? wave(t+i*3+j*32,177,1) : 0;
            art_dot(a+bend,13+i,level>0.08f ? ivory : j ? sandal : gold);
        }
    }
    art_rect(50,60,13,2,silk);
    arm(67,49,63,48,60,37,honey);
    arm(82,50,80,61,52+3*string,56,honey);
}

static void barrel(int x,int y,int w,int h,int tavil)
{
    oval(x,y,w+2,h+2,ink);
    oval(x,y,w,h+1,tavil ? bronze : wood);
    art_rect(x-w+2,y-h+2,2*w-3,h*2-3,tavil ? gold : bronze);
    for (int i=0;i<5;i++) {
        int a=y-h+2+i*(h-2)/2;
        art_line(x-w+3,a,x+w-3,a+(i&1 ? 2 : -1),tavil ? wood : sandal);
    }
    for (int i=-1;i<=1;i+=2) {
        int a=x+i*(w-2);
        art_rect(a-i*5-1,y-h+1,3,2*h,tavil ? rose : wood);
        oval(a,y,5,h,ink);
        oval(a,y,4,h-1,ivory);
        oval(a,y,3,h-3,sandal);
        oval(a,y,2,h-5,tavil ? ivory : hair);
    }
}

static void drummer(int x,int y,int bass,int high,int time,int tavil)
{
    seated(x,y,1,0,jasmine,copper);
    toss=high>bass?high:bass;
    face(x+1,y+(pose.face?0:wave(time,1160,1)+high/5),10,0,1,time%3680>3560,0,tavil?TAVIL_:MRIDANGAM_,copper);
    toss=0;
    barrel(x,y+30,22,13,tavil);
    int h=high>4 ? 1 : high ? 9 : 5, b=bass>4 ? 1 : bass ? 9 : 5;
    arm(x-11,y+14,x-21,y+20,x-24,y+29-h,copper);
    arm(x+11,y+14,x+21,y+19,x+24,y+29-b,copper);
    if (tavil) {
        stroke(x+24,y+29-b,x+15,y+28-2*b,1,silk);
        art_rect(x-25,y+28-h,4,2,ivory);
    }
    if (high>4)
        art_line(x-28,y+26,x-31,y+23,gold);
    if (bass>4)
        art_line(x+28,y+26,x+31,y+23,gold);
}

static void rhythm_player(int x,int y,int type,int hit,int t)
{
    int lift=hit>4 ? 0 : hit ? 6 : 3;
    seated(x,y,0,0,type==0 ? peacock : turmeric,amber);
    toss=hit;
    face(x-1,y+(pose.face?0:hit/6),8,0,-1,t%3300>3205,0,type==0?GHATAM_:type==1?KANJIRA_:CYMBALS_,amber);
    toss=0;
    if (type==0) {   /* ghatam, mouth at the stomach */
        oval(x,y+24,14,12,ink);
        oval(x,y+24,13,11,wood);
        oval(x+1,y+22,11,9,RGB(201,76,40));
        oval(x+4,y+20,4,3,RGB(244,127,70));
        art_rect(x-6,y+12,13,5,bronze);
        oval(x,y+12,8,2,sandal);
        oval(x,y+12,6,1,ink);
        arm(x-9,y+14,x-15,y+19,x-9-lift,y+24,amber);
        arm(x+9,y+14,x+16,y+21,x+9,y+19-lift,amber);
    } else if (type==1) {   /* kanjira, frame held in the left hand */
        oval(x+2,y+20,11,11,wood);
        oval(x+1,y+20,10,10,gold);
        oval(x+1,y+20,9,9,sandal);
        oval(x,y+19,8,8,ivory);
        art_rect(x+10,y+18,3,4,silk);
        arm(x+9,y+13,x+14,y+24,x+8,y+25,amber);
        arm(x-9,y+14,x-15,y+22,x-2-lift*2,y+19,amber);
    } else {  /* bronze talam */
        for (int s=-1;s<=1;s+=2) {
            int a=x+s*(2+lift);
            arm(x+s*8,y+14,x+s*12,y+22,a,y+21,amber);
            oval(a,y+19,2,6,gold);
            art_line(a,y+15,a,y+23,silk);
        }
    }
}

/* Scroll supported at the ankle, bow moving across the string. */
static void fiddle_pose(int x,int y,int big,int bow,int finger,complexion_t f)
{
    int neck=x+(big ? 15 : 11), base=y+(big ? 53 : 35);
    int u=x-(big ? 6 : 3), v=y+(big ? 23 : 17);
    int r=big?0:1;                         /* (the violinist's on the right is drawn a little smaller: a fuller body) */
    oval(u-3,v-5,8+r,7+r,ink);
    oval(u-3,v-5,7+r,6+r,bronze);
    oval(u+2,v+3,10+r,8+r,ink);
    oval(u+2,v+3,9+r,7+r,wood);
    oval(u+1,v+2,7+r,5+r,bronze);
    stroke(u-3,v-5,neck,base,2,hair);
    art_line(u-3,v-5,neck,base,silk);
    oval(neck,base,3,2,wood);
    art_rect(u-4,v,8,2,sandal);
    int a=neck-3-finger/2;
    arm(x+11,y+16,x+19,y+29,a,base-6-finger,f);
    a=u-17+bow;
    int b=v+9-bow/2;
    arm(x-10,y+15,x-24,y+30,a,b,f);
    art_line(a,b,u+24+bow,v-12-bow/2,ink);
    art_line(a,b+2,u+24+bow,v-10-bow/2,ivory);
    art_rect(a-2,b-1,5,4,hair);
}

static void strings_pose(int guitar,int finger,int pluck)
{
    int x=92,y=100;
    if (!guitar) {
        oval(153,98,10,10,ink);
        oval(153,98,9,9,wood);
        oval(154,95,8,6,bronze);
        oval(x,y,23,20,ink);
        oval(x,y,22,19,wood);
        oval(x,y-3,20,15,bronze);
        oval(x,y-5,18,12,RGB(232,137,55));
        oval(x,y-6,16,10,RGB(156,62,27));
        art_line(x-19,y+3,x+17,y+5,gold);
        for (int j=0;j<9;j++)
            art_rect(x-16+4*j,y+7,2,2,silk);
        /* Carved yali with a returning curl. */
        oval(168,76,6,6,gold);
        oval(169,75,4,4,wood);
        art_rect(169,70,7,4,bronze);
        art_dot(171,72,ivory);
        art_line(174,76,176,71,gold);
    } else {
        oval(89,100,20,18,ink);
        oval(110,95,15,15,ink);
        oval(89,100,19,17,sandal);
        oval(110,95,14,14,sandal);
        art_rect(88,89,22,19,sandal);
        oval(104,96,10,10,wood);
        oval(104,96,8,8,hair);
        stroke(162,80,173,77,4,bronze);
        for (int i=0;i<3;i++)
            art_rect(163+i*4,74-i,2,11,ivory);
    }
    stroke(111,93,164,81,5,wood);
    stroke(111,92,164,80,3,hair);
    for (int i=0;i<14;i++) {
        int a=111+i*4, b=92-i*12/13;
        art_line(a,b-4,a+1,b+4,guitar ? sandal : gold);
        if (!guitar && !(i%2))
            art_rect(a,b+6,3,3,bronze);
    }
    for (int i=-2;i<=2;i+=2)
        art_line(86,98+i,165,80+i,i==0 ? ivory : gold);
    art_rect(85,93,3,11,hair);
    arm(104,72,85,83,94+pluck/2,96-pluck/2,flesh);
    arm(136,72,146,93,126+finger,89-finger/4,flesh);
}

static void pipe_pose(int x,int y,int big,int finger,complexion_t f)
{
    int w=big ? 32 : 21, h=big ? 44 : 30;
    stroke(x,y,x+w,y+h,2,ink);
    art_line(x+1,y,x+w+1,y+h,bronze);
    for (int i=1;i<=4;i++) {
        int a=x+w*i/5,b=y+h*i/5;
        art_line(a-2,b+2,a+3,b-2,gold);
    }
    for (int i=0;i<8;i++)
        art_line(x+w-3-i,y+h+i/2,x+w+2+i/2,y+h-4-i,wood);
    stroke(x+w-10,y+h+5,x+w+8,y+h-8,2,gold);
    art_line(x+w-9,y+h+5,x+w+8,y+h-7,ink);
    arm(x-9,y+10,x-14,y+23,x+w/3,y+h/3+finger%3,f);
    arm(x+11,y+10,x+w,y+18,x+w*2/3,y+h*2/3+finger%2,f);
}

static void mouth_harp(int x,int y,int hit,int t,int size)
{
    seated(x,y,size,0,sapphire,amber);
    face(x,y,size ? 10 : 8,0,-1,t%3400>3290,1,MORSING_,amber);
    int a=size ? 16 : 11;
    arm(x+8,y+a,x+12,y+a+5,x+3,y+5,amber);
    arm(x-8,y+a,x-12,y+a+2,x-9-hit/2,y+4,amber);
    oval(x+1,y+5,4,3,hair);
    oval(x+1,y+5,3,2,sandal);
    art_rect(x-9,y+4,10,2,ivory);
    art_line(x-13-hit/2,y+2,x-8,y+5,gold);
}

static void keys_pose(int v,int finger,int hit,int t)
{
    int pump=v==VX_HARMONIUM, fusion=v==VX_FUSION;
    int x=100+3*finger, bellows=wave(t,870,3);
    art_rect(79,88,82,29,ink);
    art_rect(81,89,78,26,pump ? bronze : fusion ? indigo : hair);
    if (pump) {
        for (int i=0;i<4;i++) art_rect(158+2*i,91+i,1,19-i,ivory);
        art_rect(166+bellows,90,3,23,wood);
        for (int i=0;i<6;i++) oval(95+i*10,110,2,2,gold);
        art_line(82,105,157,105,silk);
    } else {
        art_rect(110,107,20,5,fusion ? coral : mint);
        for (int i=0;i<5;i++) art_rect(87+4*i,108,2,3,i==finger%5 ? gold : sandal);
        for (int i=0;i<4;i++) oval(137+i*5,109,1,2,ivory);
    }
    for (int i=0;i<18;i++) {
        art_rect(84+i*4,92,3,11,i==(x-84)/4 && t ? gold : ivory);
        if (i%7!=2 && i%7!=6) art_rect(86+i*4,91,2,7,hair);
    }
    arm(103,70,90,80,x,96-hit/2,flesh);
    arm(135,70,149,78,pump ? 166+bellows : 154,pump ? 96 : 91,flesh);
}

/* A three-oscillator synth of about 1970: a walnut case, the black panel tilted up behind the keys, rows of silver-capped
 * knobs, coloured switches, two wheels at the left. No maker's name (docs/SYNTH.md). One hand plays, one is on the filter. */
static void synth_pose(int finger,int hit,int t)
{
    const uint16_t walnut=RGB(112,56,28), grain=RGB(150,82,42), edge=RGB(68,32,20), panel=RGB(24,22,30), line=RGB(120,118,128), cap=RGB(196,198,208);
    int x=100+3*finger;
    art_rect(76,74,88,26,edge);                                   /* the panel, in its wooden frame */
    art_rect(77,75,86,24,walnut);
    art_line(79,75,160,75,grain);
    art_rect(80,77,80,21,panel);
    for (int i=1;i<4;i++) art_line(80+i*20,78,80+i*20,96,line);
    for (int row=0;row<3;row++)
        for (int i=0;i<7;i++) {
            int a=85+i*10+(i>1)*2+(i>3)*2+(i>5)*2, b=81+row*6, turn=i==4 ? wave(t+row*400,2600,2) : (i+row)%3-1;
            if (i==2 || (i==5 && row==2)) {                       /* the switches of the mixer and the filter */
                art_rect(a-2,b-1,4,3,row==1 ? coral : sky);
                continue;
            }
            art_rect(a-2,b-1,4,3,cap);                        /* (round at this size: a block and a cap) */
            art_rect(a-1,b-2,2,5,cap);
            art_dot(a+turn/2,b-1,ink);
        }
    art_rect(156,79,2,2,t%900<450 ? coral : kumkum);              /* the lamp */
    art_rect(75,99,90,17,edge);                                   /* the keyboard's box, its cheeks */
    art_rect(76,100,88,15,walnut);
    art_line(77,113,162,113,grain);
    art_rect(79,101,8,11,panel);
    art_rect(80,102,2,9,cap);
    art_rect(84,102,2,9,cap);
    art_rect(80,106-hit/4,2,2,ink);
    art_rect(84,107,2,2,ink);
    art_rect(88,101,73,11,ink);
    for (int i=0;i<18;i++) {
        art_rect(89+i*4,101,3,10,i==(x-89)/4 && t ? gold : ivory);
        if (i%7!=2 && i%7!=6) art_rect(91+i*4,101,2,6,hair);
    }
    arm(103,70,88,82,x,103-hit/2,flesh);
    arm(135,70,152,76,137,86+wave(t,2600,1),flesh);
}

static int gesture_beat(int meter,int jati,int beat)
{
    int action=pr_cycle(meter,jati,beat).action;
    if (action==K_WAVE) return -1;
    if (action==K_BEAT) return 0;
    int finger=0;
    while (beat>0 && pr_cycle(meter,jati,beat--).action==K_FINGER) ++finger;
    return 1+(finger-1)%4;
}

/* Anatomical right hand. Contact is on the beat, followed by rebound
 * and preparation. The thumb meets the counted finger on a laghu. */
static void singer_tala(int x,int y,int action,int phase,complexion_t f)
{
    int up=inflection((uint32_t)phase,100,14);
    /* Turn the wrist through edge-on, then open the palm outwards. */
    int flip=action<0 ? inflection((uint32_t)(phase+24),100,14) : 0;
    int px=x-23-flip/2, py=y+47-up-flip/2;
    arm(x-15,y+20,x-30,y+35-up/3,px,py,f);
    if (action>0) {
        oval(px,py-3,5,5,f.skin);
        for (int i=0;i<4;i++) {
            int u=px-4+3*i, v=py-10-(i==1||i==2?2:0);
            stroke(u,py-5,u,v,1,i+1==action?silk:f.light);
        }
        stroke(px+5,py-1,px-4+3*(action-1),py-8+up/4,1,f.light);
    } else {
        int dir=flip>6?-1:1, span=10-flip*10/7;
        oval(px,py,6,flip>4 && flip<10?1:3,flip>6?f.skin:f.light);
        for (int i=0;i<4;i++)
            art_line(px,py+i-2,px+span-dir*(i-1)*(i-1),py+i-2-up/4,f.light);
        stroke(px-2*dir,py,px+3*dir,py-4,1,f.skin);
    }
}

/* Magnified right hand below the drummer. Keep the entire gesture in
 * view, including the thumb crossing to the counted finger. */
static void tala_detail(int action,int phase,int beat)
{
    int lift=inflection(phase,100,8);
    int turn=action<0?8-inflection(phase,100,16):8;
    int width=turn<0?-turn:turn;
    int x=29,y=169-lift;
    cv_rect(0,145,48,40,ink);
    cv_rect(0,145,48,1,gold);
    cv_rect(47,145,1,40,bronze);
    place(29,179,7,-6,5);
    grow(179,7,5);
    oval(x,180,24,3,plum);
    art_rect(x-7,y+5,15,11,flesh.skin);
    art_rect(x-8,y+10,17,3,gold);
    for (int i=0;i<4;i++) {
        int active=action==4-i;
        int dx=(i*7-10)*turn/8, top=y-21-(i==1?3:i==3?-4:0);
        if (active) top+=6-lift/2;
        stroke(x+dx,y-5,x+dx,top,2,active?mint:flesh.light);
        oval(x+dx,top,2,2,active?mint:flesh.light);
        if (active) oval(x+dx,top-6,3,3,mint);
    }
    oval(x,y,3+width,10,turn<0?flesh.light:flesh.skin);
    int thumb=action>0?x+18-7*action:x-2*turn;
    int tip=action>0?y-15+lift/2:y-6;
    stroke(x-turn,y+2,thumb,tip,2,flesh.light);
    oval(thumb,tip,2,2,silk);
    if (turn<0) {
        art_line(x-6,y-3,x+3,y+1,wood);
        art_line(x+3,y+1,x+6,y+5,wood);
    }
    if (!action && phase<18)
        for (int s=-1;s<=1;s+=2) {
            art_line(x+s*16,y+5,x+s*24,y+1,gold);
            art_line(x+s*16,y+8,x+s*23,y+10,gold);
        }
    char n[4];
    ui_text(66,171,&FONT_XS,pr_number(n,beat),gold,1);
    const tala_t *t=tala_get(cm_now(CP_TALA));
    for (int i=0;i<t->aksharas;i++) {
        int dx=146/t->aksharas, w=i==beat-1?8:t->kriya[i]==K_FINGER?3:6;
        int u=163+(2*i+1-t->aksharas)*dx/2-w/2;
        cv_rect(u,179-w/2,w,w,i==beat-1?gold:ivory);
        if (t->kriya[i]==K_WAVE) cv_rect(u+2,181-w/2,w-4,w-4,ink);
    }
}

static void kutcheri(const cm_status_t *st,const raga_t *g)
{
    static gesture_t note, percussion[4], cymbal;
    static const costume_t *const dress[]={&peacock,&lotus,&sapphire,&turmeric,&jasmine,&violet,&sapphire,&lotus,&peacock,
        &peacock,&violet,&turmeric,&sapphire,&jasmine,&lotus,&peacock,&sapphire,&lotus,&violet,&peacock,&sapphire};
    int v=cm_get(CP_VOICE), paired=cm_has_violin(), temple_band=v==VX_NADASWARAM;
    int playing=st->playing || st->lead_src, active=st->swara>=0;
    int t=playing ? (int)(ui.last_draw%3600000u) : 0;
    int pluck=active ? gesture(&note,st->strikes,ui.last_draw) : 0;
    int hit[4];
    for (int i=0;i<4;i++)
        hit[i]=st->playing ? gesture(&percussion[i],st->hands[i],ui.last_draw) : 0;
    int bend=active ? (int)(st->melody_cents-raga_cents(g,st->octave*g->n+st->swara)) : 0;
    int finger=active ? 2*st->swara+(bend>55)-(bend< -55) : 3;

    flesh=*people[v].skin;
    int child=v==VX_SWARA_GIRL || v==VX_SWARA_BOY;
    int woman=v==VX_SWARA_WOMAN || v==VX_SWARA_GIRL || v==VX_ELECTRIC || v==VX_KEYS || v==VX_JALA || v==VX_VIOLA || v==VX_CHITRAVINA || v==VX_VEENA || v==VX_VIOLIN;
    int back=st->acc_swara>=0 && (!paired || cm_violin_level());
    int off=cm_absent();                  /* (whoever is silenced has left the stage) */
    away=(off&1)<<DRUMMER | (off>>1&1)<<POT | (off>>2&1)<<REAR_RIGHT | (off>>3&1)<<DRONE_SEAT | (off>>4&1)<<RIGHT_WING;
    ensemble_step(st,g,v,paired || temple_band,back,ui.last_draw);
    const expression_t *lead=&show.actor[LEADER];
    int bow=back ? show.actor[RIGHT_WING].bow/66 : -4;
    int beat=st->aksharas ? 1+st->akshara : 0;
    int detail=beat && vx_singer(v);
    char num[8];

    cv_begin(240,185,ink);
    place(0,0,8,0,0);
    occasion=cm_get(CP_STAGE)==ST_CONCERT ? 1 : cm_get(CP_STAGE)>=ST_CONCERT_RTP ? 2 : 0;
    garb_step(st,v);
    backdrop(t);
    place(120,32,9,0,5);
    perform(DRONE_SEAT,34);
    if (temple_band) {
        /* The ottu, second tavil and bronze cymbals behind the two reeds. */
        if (!(off&8)) {
            seated(63,32,0,0,turmeric,copper);
            face(63,32,8,0,1,t%2971>2861,0,OTTU_,copper);
            pipe_pose(63,38,0,0,copper);
        }
        place(169,33,8,-6,0);
        grow(33,10,-1);
        perform(POT,33);
        if (!(off&2)) {
            seated(169,33,0,0,jasmine,honey);
            face(169,33,8,0,-1,t%3800>3700,0,TAVIL2_,honey);
            barrel(169,55,16,9,1);
            arm(160,46,153,48,152,53-hit[2],honey);
            arm(178,46,188,48,185,53-hit[3],honey);
            art_line(185,53-hit[3],178,50-hit[3]*2,silk);
        }
        place(203,36,8,-1,0);
        grow(36,10,-4);
        perform(REAR_RIGHT,36);
        if (!(off&4)) rhythm_player(203,36,2,gesture(&cymbal,st->talam,ui.last_draw),t);
    } else {
        place(120,32,8,detail?3:-1,0);        /* (clear of the drummer's head, who sits further back for the tala hand) */
        grow(32,9,detail?-3:-2);
        perform(DRONE_SEAT,34);
        if (!(off&8)) drone_player(st,t);
        place(170,34,9,-6,5);
        grow(34,10,-1);
        perform(POT,34);
        if (!(off&2)) rhythm_player(170,34,0,hit[2],t);
        place(205,41,8,-1,0);
        grow(41,10,-7);
        perform(REAR_RIGHT,41);
        if (paired && !(off&4)) {
            if (cm_morsing()) mouth_harp(205,41,hit[3],t,0);
            else rhythm_player(205,41,1,hit[3],t+700);
        }
    }

    place(37,82,10,-4,0);
    grow(82,11,detail?4:21);              /* (a little further back, above the tala hand) */
    perform(DRUMMER,82);
    if (!(off&1)) drummer(37,82,hit[1],hit[0],t,temple_band);
    place(203,82,10,4,0);
    grow(82,11,21);
    perform(paired || temple_band ? RIGHT_WING:REAR_RIGHT,82);
    if (off&(paired ? 16 : temple_band ? 0 : 4)) {
        /* nobody */
    } else if (paired || temple_band) {
        seated(203,82,1,paired,paired ? lotus : peacock,amber);
        face(201,82,10,paired,-1,t%4020>3880,0,paired?FIDDLER_:REED2_,amber);
        if (paired)
            fiddle_pose(203,82,0,bow,back ? st->acc_swara : 1,amber);
        else
            pipe_pose(198,88,0,back ? st->acc_swara : 0,amber);
    } else if (cm_morsing()) {
        mouth_harp(202,83,hit[3],t,1);
    } else {
        /* The kanjira player occupies the right wing without a violin. */
        seated(202,83,1,0,sapphire,amber);
        face(201,83,10,0,-1,t%3400>3290,0,KANJIRA_,amber);
        oval(206,109,17,17,ink);
        oval(206,109,16,16,gold);
        oval(205,109,15,15,wood);
        oval(204,108,14,14,sandal);
        oval(204,107,13,13,ivory);
        art_rect(220,106,3,6,silk);
        arm(214,98,224,110,214,118,amber);
        arm(189,98,182,111,192+hit[3],108-hit[3]/2,amber);
    }

    /* The players at the sides leave the lead x 62 to 185 at the chest and 66 to 174 at the lap. Each instrument fills
     * as much of that as its shape and the lead's sway allow (width and height in eighths, then moved right and down);
     * tests/stage_room_test.py checks that none reaches another player. */
    static const struct { int8_t wide, tall, right, down; } hold[VX_NLEAD]={
        [VX_VEENA]={8,8,1,34}, [VX_GUITAR]={8,9,2,29}, [VX_CHITRAVINA]={8,8,1,33}, [VX_JALA]={8,8,0,34},
        [VX_HARMONIUM]={9,8,-5,33}, [VX_SLIDE]={9,8,1,33}, [VX_KEYS]={9,9,0,24}, [VX_FUSION]={10,9,0,24}, [VX_SYNTH]={9,9,0,24},
        [VX_MANDOLIN]={11,10,-1,23}, [VX_SAX]={12,11,0,24}, [VX_VIOLIN]={11,11,1,20}, [VX_ELECTRIC]={11,11,1,20},
        [VX_VIOLA]={11,11,1,20}, [VX_NADASWARAM]={11,10,0,25}, [VX_FLUTE]={9,9,-4,26}};
    place(120,52,child?8:9,0,child?33:26);
    pose.child=child;
    perform(LEADER,52);
    modern=v==VX_SYNTH;
    seated(120,52,3,woman,*dress[v],flesh);
    modern=0;
    int singing=vx_singer(v) && active;
    int mouth=singing ? ((st->syl=='R' || st->syl=='N')?1:2)+(ui.last_draw-show.onset<160) : 0;
    face(120,52,child?18:17,woman,0,0,mouth,v,flesh);
    if (hold[v].wide) {
        place(120,52,hold[v].wide,hold[v].right,hold[v].down);
        grow(52,hold[v].tall,hold[v].down);
        perform(LEADER,52);
    }
    switch (v) {
    case VX_KEYS: case VX_FUSION: case VX_HARMONIUM:
        keys_pose(v,finger,pluck,t);
        break;
    case VX_SYNTH:
        synth_pose(finger,pluck,t);
        break;
    case VX_JALA: {
        int a=st->strikes&1;
        for (int i=-4;i<=4;i++) {
            int x=120+11*i, y=110-i*i, r=7-i/3;
            oval(x,y,r,7,ivory);
            oval(x,y-3,r,4,gold);
            oval(x,y-3,r-1,3,sky);
            art_line(x-r+2,y-4,x+2,y-4,silk);
            if (pluck && i==finger/2-3) oval(x,y-4,3,1,ivory);
        }
        for (int i=0;i<2;i++) {
            int x=i ? 145 : 95, k=i==a ? finger/2-3 : (i ? 3 : -3);
            arm(i ? 136 : 104,72,i ? 151 : 89,79,x,86,flesh);
            stroke(x,86,120+11*k,105-k*k-(i==a ? pluck/2 : 10),1,sandal);
            art_line(x,85,120+11*k,104-k*k-(i==a ? pluck/2 : 10),silk);
        }
        break;
    }
    case VX_SLIDE: {
        int x=147-2*finger;
        oval(92,100,19,17,wood);
        oval(108,99,15,14,bronze);
        oval(98,98,12,12,sandal);
        oval(98,98,9,9,ink);
        stroke(109,97,167,94,5,hair);
        for (int i=0;i<11;i++) art_rect(116+4*i,91,1,10,sandal);
        for (int i=0;i<4;i++) art_line(85,96+2*i,169,92+2*i,silk);
        arm(105,71,88,80,94,97-pluck/2,flesh);
        arm(136,71,150,79,x,91,flesh);
        stroke(x,89,x+2,101,2,sky);
        art_line(x-1,89,x+1,101,ivory);
        break;
    }
    case VX_VIOLA:
        oval(116,81,14,12,wood);
        oval(116,81,13,11,bronze);
        fiddle_pose(120,54,1,active ? lead->bow/45 : -3,finger,flesh);
        break;
    case VX_MANDOLIN:
        oval(101,94,17,15,ink);
        oval(101,94,16,14,kumkum);
        oval(105,91,13,10,coral);
        stroke(107,91,155,69,4,hair);
        for (int i=0;i<10;i++) art_line(114+i*4,84-2*i,116+i*4,91-2*i,sandal);
        stroke(153,70,163,65,4,plum);
        for (int i=0;i<5;i++) oval(153+2*i,68-i+(i%2 ? 5 : -3),1,1,gold);
        art_rect(99,88,4,13,ivory);
        for (int i=-2;i<=2;i+=2) art_line(92,98+i,159,67+i,silk);
        arm(105,71,88,82,96+pluck/2,96-pluck/2,flesh);
        arm(136,71,149,92,129+finger,83-finger/2,flesh);
        break;
    case VX_CHITRAVINA: {
        int x=145-finger*2;
        oval(88,104,20,17,wood);
        oval(88,101,18,14,bronze);
        oval(156,108,11,10,wood);
        art_rect(76,89,93,16,wood);
        art_rect(80,91,84,9,hair);
        for (int i=0;i<6;i++) art_line(80,91+i*2,169,91+i*2,i<3 ? silk : sandal);
        for (int i=0;i<11;i++) oval(101+6*i,105,1,2,gold);
        oval(169,93,6,7,bronze);
        oval(168,92,3,4,gold);
        arm(103,70,85,80,92+pluck/2,94-pluck/2,flesh);
        arm(136,71,151,82,x,90,flesh);
        stroke(x-2,88,x+1,99,2,ivory);
        break;
    }
    case VX_SAX: {
        int x=120;
        stroke(x,59,131,63,1,hair);
        stroke(131,63,114,102,4,bronze);
        stroke(131,63,114,102,2,gold);
        oval(122,102,12,11,gold);
        oval(122,99,6,7,peacock.cloth);
        stroke(130,104,143,85,5,gold);
        oval(143,84,11,6,silk);
        oval(143,83,9,4,bronze);
        oval(144,82,7,3,hair);
        for (int i=0;i<7;i++) oval(129-2*i,68+5*i,2,2,ivory);
        arm(104,72,97,90,119,88+finger/4,flesh);
        arm(136,71,145,77,126,72+finger/3,flesh);
        break;
    }
    case VX_VEENA: case VX_GUITAR:
        strings_pose(v==VX_GUITAR,finger,pluck);
        break;
    case VX_ELECTRIC: case VX_VIOLIN:
        fiddle_pose(120,54,1,active ? lead->bow/49 : -3,finger,flesh);
        break;
    case VX_FLUTE: {
        int y=58;
        arm(103,71,97,83,130,y+3,flesh);
        arm(137,71,153,81,149,y+4,flesh);
        stroke(111,y,172,y+6,2,bronze);
        stroke(111,y-1,172,y+5,1,gold);
        for (int i=0;i<8;i++) {
            int x=127+4*i;
            art_rect(x,y+(x-111)/10,2,2,ink);
            if (i<3 || (i>3 && i<7))
                art_rect(x,y-1-(finger==2*i ? 3 : 0),3,5,flesh.light);
        }
        art_rect(164,y+2,3,5,kumkum);
        art_rect(169,y+2,2,5,kumkum);
        break;
    }
    case VX_SWARA_WOMAN: case VX_SWARA_GIRL: case VX_SWARA_BOY:
    case VX_SWARA: {
        int thanks=show.live?lead->salute:0;
        int lift=show.live?(lead->lift+16)/32:0;
        int reach=thanks && lead->look<0?thanks/2:0;
        int answer=thanks && lead->look>0?thanks:0;
        if (beat) singer_tala(120,52,gesture_beat(cm_now(CP_TALA),1,beat-1),st->tala_phase,flesh);
        else arm(104,71,94-reach,91-lift/3,87-reach,98-(answer?0:lift),flesh);
        int cue=answer?answer:beat?lift:0;
        arm(136,71,149+answer/3,91-cue/3,153+answer/2,102-cue,flesh);
        if (cue || (!beat && lift)) {
            int right=cue!=0, dir=right?1:-1;
            int x=right?153+answer/2:87-reach, y=right?102-cue:98-lift;
            oval(x,y,5,3,flesh.light);
            for (int i=0;i<3;i++) art_line(x,y+i-1,x+dir*(8-i),y-4+2*i,flesh.light);
        }
        /* Vocal mic and boom. */
        art_rect(155,95,3,26,ink);
        art_rect(148,120,14,2,ink);
        stroke(132,65,156,96,1,ink);
        art_line(132,64,156,95,sandal);
        oval(130,63,4,3,hair);
        art_line(128,61,131,61,ivory);
        break;
    }
    default:
        pipe_pose(120,58,1,finger,flesh);
        break;
    }
    place(0,0,8,0,0);
    /* The sounding note sits above the lead. An octave dot travels with it. */
    if (active || back) {
        int x=120, y=17+pluck/2;             /* (the first 7 rows are the title's) */
        int oct=active ? st->octave : 0;
        const char *n=active && st->anya ? raga_anya_name(g,oct*g->n+st->swara)
                                          : raga_swara_name(g,active ? st->swara : st->acc_swara);
        uint16_t c=!active ? sky : st->lead_src==2 ? mint : white;
        int w=text_w(&FONT_M,n)/2+6;
        cv_rect(x-w,y-5,2*w+1,31,bronze);
        cv_rect(x-w+1,y-4,2*w-1,29,ink);
        ui_text(x,y-1,&FONT_M,n,c,1);
        if (oct)
            cv_rect(x-1,oct>0 ? y-4 : y+22,3,3,c);
    }
    if (detail) {
        tala_detail(gesture_beat(cm_now(CP_TALA),1,beat-1),st->tala_phase,beat);
    } else if (beat) {
        num[0]=(char)('0'+beat%10); num[1]=0;
        if (beat>=10) { num[1]=num[0]; num[0]='1'; num[2]=0; }
        ui_text(10,169,&FONT_XS,num,beat==1 ? white : gold,1);
    }
    if (detail) return;
    if (st->playing)
        beat_dots(st->aksharas>12?128:120,173,cm_now(CP_TALA),st->akshara,st->aksharas!=0,1);
    else {
        cv_rect(0,168,240,16,ink);
        static const char *const say[]={"^SCL^ RAGA   ^FX^ SOUND   PRESS ^PLAY","^SEQ^ PRACTICE    PRESS ^PLAY",
            "^ENV^ DRONE   ^LFO^ TALA   PRESS ^PLAY","^REC^ ^ARP^ SONGS    PRESS ^PLAY"};
        if (ui.paused) ui_control(120,168,"PAUSED   ^PLAY^ GOES ON   HOLD ^PLAY^ ENDS",1);
        else ui_control_in(&FONT_B,120,167,say[plat_ms()/3000%4],1);
    }
}
