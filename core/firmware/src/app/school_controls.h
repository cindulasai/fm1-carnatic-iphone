/* SPDX-License-Identifier: GPL-3.0-only */
#include "../dsp/school.h"

static void turn(int p,int32_t d,int tone);
static struct { int active,mode,ex,line,speed,bpm,current,flow,part; } study;
static const char *const part_name[]={"LISTEN + YOUR TURN","LISTEN ONLY","YOUR TURN ONLY"};
static const char *const subjects[]={"SARALI","JANTA","DATU"};

/* The concert's raga, or the one chosen here with PRESETS. */
static int study_id(void) { return study.current ? study.current-1 : cm_get(CP_RAGA); }

static void study_raga(int d)              /* back on the concert's, it follows again */
{
    int id=catalog[(catalog_pos(study_id())+RAGA_N+d%RAGA_N)%RAGA_N];
    study.current=id==cm_get(CP_RAGA)?0:id+1;
    study.ex=study.line=0;
}

static int study_series(void)
{
    return BOOK+study.mode;
}

static int study_limit(int x,int lo,int hi)
{
    return x<lo ? lo : x>hi ? hi : x;
}

static void study_start(void)
{
    int id=study_id();
    const raga_t *g=raga_get(id);
    study.ex=study_limit(study.ex,0,school_sets(g,study_series())-1);
    study.line=study_limit(study.line,0,school_count(g,study_series(),study.ex)-1);
    study.line&=~1;
    cm_school(id,study_series(),study.ex,study.line,study.speed,study.bpm,study.flow+2*study.part);
    ann_say(subjects[study.mode],0,ANN_NOW);
}

static void study_input(uint32_t down)
{
    int restart=!!(down&(1u<<B_PLAY));
    study.line=cm_school_line();
    study.ex=cm_book_ex();
    study.line&=~1;
    if (restart && cm_book_done()) study.ex=study.line=0;
    if (down&(1u<<B_SEL)) {
        study.part=(study.part+1)%3;
        restart=1;
        ann_say(part_name[study.part],0,ANN_NOW);
    }
    int jump=!!(down&(1u<<B_OCTUP))-!!(down&(1u<<B_OCTDN));
    if (jump) {
        study.mode=(study.mode+3+jump)%3;
        study.ex=study.line=0;
        restart=1;
    }
    for (int r=0;r<NE;r++) {
        int d=study_limit(plat_enc(r),-1000,1000);
        if (!d) continue;
        switch (r) {
        case EN_PRESET: study_raga(d); break;
        case EN_ALGO: study.ex+=d; study.line=0; break;
        case EN_SELECT: study.line+=2*d; break;
        case EN_K1: study.bpm=study_limit(study.bpm+d,40,140); break;
        case EN_K2: study.speed=study_limit(study.speed+d,0,2); break;
        case EN_K4: turn(CP_VOICE,d,0); continue;
        case EN_K3: study.flow=d>0; break;
        default: continue;
        }
        restart=1;
    }
    if (restart) study_start();
}
