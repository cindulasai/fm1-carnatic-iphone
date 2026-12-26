/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* Teaching material derived from the raga and tala tables, so a lesson can only say what the synth does.
 * Included by studio.h; see docs/STUDIO.md. */
#include <stdint.h>
#include "raga.h"
#include "tala.h"

/* ---- Raga Comparison: pairs the ear confuses. Stable catalogue IDs. ---- */
static const uint8_t compare_pairs[][2]={
    {5,111},{5,117},{11,43},{61,104},{10,9},{7,100},{8,14},{39,103},{1,42},{75,4},{18,70}
};
#define COMPARE_PAIRS ((int)(sizeof compare_pairs/sizeof *compare_pairs))
static inline uint16_t raga_mask(const raga_t *g)
{
    uint16_t m=0;
    for (int i=0;i<g->n;i++) m|=1u<<g->sthana[i];
    return m;
}
static const char *const sthana_name[]={"SA","RI1","RI2","GA2","GA3","MA1","MA2","PA","DHA1","DHA2","NI2","NI3"};
/* Names of the swaras in mask a and not in b, space separated. */
static inline void mask_names(char *out,uint16_t a,uint16_t b)
{
    char *p=out;
    *p=0;
    for (int s=0;s<12;s++) if ((a&~b)>>s&1) {
        if (p!=out) *p++=' ';
        for (const char *n=sthana_name[s];*n;) *p++=*n++;
    }
    *p=0;
}

/* ---- Lakshana Studio ---- */
static const char *const gamaka_word[]={"STEADY","KAMPITA UP","KAMPITA LOW","NOKKU","MOVING"};

/* ---- Gamaka Masterclass: each lesson picks a phrase in which the engine itself sounds that ornament. ---- */
enum { OR_KAMPITA, OR_NOKKU, OR_MOVING, OR_JARU, OR_JANTA, OR_ORIKKAI, OR_N };
static const char *const ornament_name[OR_N]={"KAMPITA","NOKKU","ALWAYS MOVING","JARU","JANTA","ORIKKAI"};
static const char *const ornament_note[OR_N]={"SWUNG ON THE NOTE","STRESS FROM ABOVE","NEVER RESTS","SLIDE BETWEEN NOTES",
                                              "REPEAT STRUCK FROM BELOW","FLICK BEFORE A LOWER NOTE"};
static inline int ornament_swara(const raga_t *g,int kind)
{
    for (int i=0;i<g->n;i++) {
        int k=g->gamaka[i];
        if (kind==OR_KAMPITA?(k==GK_KU || k==GK_KL):kind==OR_NOKKU?k==GK_NU:kind==OR_MOVING?k==GK_MV:0) return i;
    }
    return -1;
}
/* Window of a signature phrase around position j, at most 8 notes. */
static inline int phrase_window(const int8_t *p,int n,int j,int8_t *out)
{
    int a=j-3<0?0:j-3,b=a+8>n?n:a+8;
    for (int i=a;i<b;i++) out[i-a]=p[i];
    return b-a;
}
static inline int ornament_phrase(const raga_t *g,int kind,int8_t *out)
{
    int8_t p[RAGA_MAXPH];
    int t=kind<OR_JARU?ornament_swara(g,kind):-1;
    for (int i=0;i<RAGA_NPRAY;i++) {
        int n=raga_prayoga(g,i,p,RAGA_MAXPH);
        for (int j=0;j<n;j++) {
            int hit=kind<OR_JARU?t>=0 && raga_note(g,p[j])==t:
                    kind==OR_JARU?j+1<n && (p[j+1]-p[j]>=2 || p[j]-p[j+1]>=2):
                    kind==OR_JANTA?j+1<n && p[j]==p[j+1]:0;
            if (hit && n>=4) return phrase_window(p,n,j,out);
        }
    }
    if (kind==OR_ORIKKAI) return raga_scale(g,1,out,5);
    /* No attested phrase carries it: show the ornament on the scale where the engine would use it. */
    int n=raga_scale(g,0,out,8);
    if (kind==OR_JANTA) { out[0]=out[1]=2; out[2]=out[3]=1; out[4]=0; return 5; }
    if (kind==OR_JARU) { out[1]=out[0]+3; out[2]=out[0]; out[3]=out[0]+4; return 4; }
    return n<4?4:n>6?6:n;
}

/* ---- Guided Manodharma: alapana, swara, sequence, mora, each from one signature phrase ---- */
static const char *const manodharma_stage[]={"ALAPANA","SWARA PHRASE","SEQUENCE","MORA"};
static const char *const manodharma_ask[]={"HOLD EACH NOTE AND SHAPE IT","SING IT BACK TO THE BEAT",
                                           "REPEAT IT ONE NOTE HIGHER","THREE TIMES, LAND ON SAMAM"};
static inline int manodharma_make(const raga_t *g,int stage,int row,int8_t *notes,int *holds)
{
    int8_t p[RAGA_MAXPH];
    int n=raga_prayoga(g,row%RAGA_NPRAY,p,RAGA_MAXPH),m=0;
    *holds=0;
    if (stage==0) {
        for (int i=0;i<n && i<4;i++) {
            notes[m++]=p[i];
            *holds|=1<<m;
            notes[m++]=p[i];
        }
    } else if (stage==1) {
        for (;m<n;m++) notes[m]=p[m];
        int len=n>8?16:8;
        while (m<len) { *holds|=1<<m; notes[m]=notes[m-1]; ++m; }
    } else if (stage==2) {
        int up=1;
        for (int i=0;i<4;i++) {
            notes[i]=p[i];
            notes[i+4]=p[i]+1;
            if (p[i]+1>RAGA_LMAX(g) || (i && !raga_ok(g,p[i-1]+1,p[i]+1))) up=0;
        }
        if (!up) for (int i=0;i<4;i++) notes[i+4]=p[i];
        m=8;
    } else {
        for (int blk=0;blk<3;blk++) {
            int b=6*blk;
            notes[b]=p[0];
            notes[b+1]=p[1];
            notes[b+2]=p[2];
            for (int i=3;i<(blk==2?4:6);i++) { notes[b+i]=p[2]; *holds|=1<<(b+i); }
        }
        m=16;
    }
    return m;
}

/* ---- Eduppu and korvai: a mukthayam (phrase three times, equal gaps) ends on samam. The start is the eduppu. ----
 * Pulses are matras. K pulses end at the samam: SAMAM K=N, ANAGATA starts 1 or 2 aksharas after it, ATITA before it. */
static const uint8_t korvai_talas[]={TALA_ADI,TALA_RUPAKA,TALA_MISRA_CHAPU,TALA_KHANDA_CHAPU};
static const char *const eduppu_name[]={"SAMAM","ANAGATA 1","ANAGATA 2","ATITA 1","ATITA 2"};
typedef struct { int tala,N,g,K,R,P,G,strokes; } korvai_t;
static inline korvai_t korvai_make(int row,int eduppu)
{
    korvai_t k={.tala=korvai_talas[row/8%4]};
    const tala_t *t=tala_get(k.tala);
    k.g=t->gati;
    k.N=t->aksharas*t->gati;
    k.K=k.N+(eduppu>=3?k.g*(eduppu-2):-k.g*eduppu);
    /* Run-in R pulses, then P G P G P: phrases of at least two pulses, one only if nothing else fits. */
    for (int low=2;low>=1;low--) {
        int count=0;
        for (int pick=-1;;pick=row%8%count) {
            int at=0;
            for (int r=0;r<4;r++) for (int p=k.K/3;p>=low;p--) {
                int rest=k.K-r-3*p;
                if (rest<2 || rest%2) continue;
                if (at++==pick) { k.R=r; k.P=p; k.G=rest/2; k.strokes=r+3*p; return k; }
            }
            if (pick>=0) break;
            if (!(count=at)) break;
        }
    }
    return k;
}
static inline int korvai_only(int row,int eduppu)   /* every variant is this one: nothing else fits the tala */
{
    korvai_t a=korvai_make(row,eduppu);
    for (int i=0;i<8;i++) {
        korvai_t b=korvai_make((row&~7)|i,eduppu);
        if (a.P!=b.P || a.G!=b.G || a.R!=b.R) return 0;
    }
    return 1;
}
/* The stroke wanted at pulse q of the K pulses (0 none): 1 run-in, 2 phrase start, 3 phrase body. */
static inline int korvai_at(const korvai_t *k,int q)
{
    if (q<0 || q>=k->K) return 0;
    if (q<k->R) return 1;
    q-=k->R;
    int b=q%(k->P+k->G);
    return b>=k->P?0:b?3:2;
}
/* Which pulse of a 4N round is struck: the guru's half ends on samam at 2N, the student's at 4N (0). */
static inline int korvai_round_at(const korvai_t *k,int p)
{
    int n=k->N;
    if (p==2*n || p==4*n) return 4;
    return p<2*n?korvai_at(k,p-(2*n-k->K)):korvai_at(k,p-(4*n-k->K));
}

/* ---- Student journey: the traditional order of learning names the levels. ---- */
static const char *const level_name[]={"SARALI","JANTA","ALANKARA","GEETHAM","SWARAJATI","VARNAM","KRITI","MANODHARMA"};
static inline int journey_level(int flowers)
{
    static const uint16_t from[]={0,3,10,25,50,90,150,240};
    int l=0;
    for (int i=1;i<8;i++) if (flowers>=from[i]) l=i;
    return l;
}
static inline int journey_next(int flowers)
{
    static const uint16_t from[]={3,10,25,50,90,150,240,0};
    return from[journey_level(flowers)];
}
