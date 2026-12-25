/* SPDX-License-Identifier: GPL-3.0-only */
#include "../dsp/studio.h"

static const char *const courses[]={"SHRUTI MATCH","SWARA EAR","ALANKARA","GEETHAM",
                                    "RAGA QUIZ","OCTAVES","KALPANASWARA","PROGRESS",
                                    "PHRASES","MISSING SWARA","GAMAKA","DAILY","SWARAJATI","VARNAM",
                                    "LAKSHANA","COMPARE","ADAPTIVE GURU","KORVAI","GAMAKA CLASS","MANODHARMA","TALA MASTER","ABOUT","RESET","SARALI + JANTA"};
#define ABOUT COURSE_COUNT                 /* the list's last entry, not a course: about_ui.h, studio.page 3 */
#define RESET (COURSE_COUNT+1)             /* before it, not a course either: reset_ui.h, studio.page 4 */
#define LESSONS (COURSE_COUNT+2)           /* the list's first entry: LFO's lesson book */
/* The list as it is shown. Course numbers, and with them the saved progress, keep their old order. */
static const struct { const char *name; uint8_t n, at[7]; } groups[]={
    {"FOUNDATIONS",7,{LESSONS,MATCH,OCTAVES,ALANKARA,CURVE,ORNAMENT,DAILY}},
    {"EAR",7,{ECHO,EAR,GAP,IDENTIFY,COMPARE,LAKSHANA,GURU}},
    {"RHYTHM",2,{RHYTHM,KORVAI}},
    {"REPERTOIRE",5,{GEETHAM,SWARAJATI,VARNAM,KALPANA,MANODHARMA}},
    {"MORE",3,{PROGRESS,RESET,ABOUT}},
};
#define GROUPS ((int)(sizeof groups/sizeof *groups))
static int group_of(int mode,int *row)
{
    for (int g=0;g<GROUPS;g++) for (int i=0;i<groups[g].n;i++) if (groups[g].at[i]==mode) { *row=i; return g; }
    return *row=0;
}
static struct record {
    uint32_t magic;
    uint16_t tries[3],right[3];
    uint8_t set[PROGRESS],row[PROGRESS],bpm,course,raga;
    uint8_t visited[PROGRESS][10];
    uint32_t sum;
} record;
_Static_assert(sizeof record<=256,"the notes after it (plat_store_note)");
static struct studio_state {
    int page,mode,set,row,id,flow,bpm,guess,target,choices[3],tune,offset,result,saved;
    int hits,taps,last_tap,level,streak,nq,fresh;
    uint16_t queue[4];
    uint32_t seed,tap_ms;
} studio, courses_saved[COURSE_COUNT] EN_POOL;
static int studio_return, lesson_bpm;    /* the lessons' tempo, kept while TALA MASTER runs at the metronome's */
/* One flower counter per coaching course, flat from ECHO: the legacy MATCH row, then the unused SWARA EAR row. */
/* Set markers run on into the next row's unused bytes: eleven geethams need them. */
static uint8_t *rec_mark(int m,int k) { return (uint8_t *)record.visited+10*m+k; }
static uint8_t *rec_flowers(int m) { return (uint8_t *)record.visited+m-ECHO; }
static int journey_total(void)
{
    int t=(record.right[0]+record.right[1]+record.right[2])/2;
    for (int m=ECHO;m<COURSE_COUNT;m++) t+=*rec_flowers(m);
    return t;
}
/* Tomorrow's revision: the weakest quiz under 70 %, else the least-practised course already begun, else DAILY. */
static int journey_revise(void)
{
    static const uint8_t quiz_course[]={MATCH,EAR,IDENTIFY};
    int best=-1,low=101;
    for (int i=0;i<3;i++) {
        int r=record.tries[i]>=3?100*record.right[i]/record.tries[i]:100;
        if (r<70 && r<low) { low=r; best=quiz_course[i]; }
    }
    if (best>=0) return best;
    for (int m=ECHO;m<COURSE_COUNT;m++) {
        int v=*rec_flowers(m);
        if (v && v<low) { low=v; best=m; }
    }
    return best>=0?best:DAILY;
}

static void studio_leave(void)
{
    studio_return=studio.page;
    if (studio.page==2 && studio.mode!=PROGRESS) courses_saved[studio.mode]=studio;
    if (studio.page==2 && studio.mode==RHYTHM) studio.bpm=lesson_bpm;
    studio.page=0;
}

static void studio_new(void);
static void about_turn(int);
static void studio_enter(void)
{
    int m=studio.mode;
    if (m==RHYTHM) lesson_bpm=studio.bpm;
    if (m!=PROGRESS && courses_saved[m].page) {
        uint32_t seed=studio.seed;
        studio=courses_saved[m];
        studio.seed=seed;
        visit_page(CM_REC+m);
    } else {
        studio.flow=0;
        studio.page=2;
        studio.result=0;
        visit_page(m==PROGRESS?CM_MENU:CM_REC+m);
        studio_new();
    }
}

static int quiz(int m) { return m<=EAR || m==IDENTIFY; }
static uint32_t record_sum(const struct record *p)
{
    const uint8_t *v=(const uint8_t *)p;
    uint32_t sum=0;
    for (unsigned i=0;i<sizeof *p-sizeof p->sum;i++) sum=sum*31+v[i];
    return sum;
}
static int record_store(void)
{
    record.sum=record_sum(&record);
    return plat_store_save(OBJ_SCENE3,&record,sizeof record);
}
/* A quiz answer or a flower: the course <<1, right or not. */
static void score_add(uint32_t v)
{
    int m=v>>1, ok=v&1;
    if (quiz(m)) {
        int k=m==IDENTIFY?2:m;
        if (record.tries[k]<65535) { ++record.tries[k]; record.right[k]+=ok; }
    } else if (m>=ECHO && m<COURSE_COUNT && *rec_flowers(m)<255) ++*rec_flowers(m);
}
/* Kept at once, by itself: a note beside the record, no erase, so the lesson's sound goes on. */
static void score(int m,int ok)
{
    uint32_t v=(uint32_t)(m<<1|ok);
    score_add(v);
    studio.saved=plat_store_note(OBJ_SCENE3,v)==0 || record_store()==0?0:-1;
}
static void scores_clear(void)
{
    for (int i=0;i<3;i++) record.tries[i]=record.right[i]=0;
    for (int m=ECHO;m<COURSE_COUNT;m++) *rec_flowers(m)=0;
    for (int i=0;i<COURSE_COUNT;i++) courses_saved[i].page=0;
}
static void studio_init(void)
{
    struct record p;
    uint32_t used=100;
    if (plat_store_load(OBJ_SCENE3,&p,sizeof p)!=(int)sizeof p || p.magic!=0x31555453 ||
        p.sum!=record_sum(&p) || (p.course>=PROGRESS && p.course!=255) || p.bpm<40 || p.bpm>140 || p.raga>=RAGA_N)
        record=(struct record){.magic=0x31555453,.bpm=60,.course=255};
    else {
        record=p;
        plat_store_noted(OBJ_SCENE3,&used,score_add);
    }
    if (used>50) record_store();           /* (its erase now, before there is sound: a lesson never needs one) */
    studio.mode=record.course==255?LESSONS:record.course;
    studio.page=0;
    studio.bpm=record.bpm;
    studio.seed=plat_ms()|1;
}

static int studio_random(unsigned bound)
{
    studio.seed=studio.seed*1664525u+1013904223u;
    return (studio.seed>>8)%bound;
}
#include "coach_controls.h"
static void studio_play(void)
{
    cm_drill(studio.id,studio.mode,studio.set,studio.row,studio.bpm,studio.offset+studio.tune);
    if (studio.flow) cm_auto(1);
}
static void studio_new(void)
{
    int m=studio.mode;
    int next_question=studio.result;
    studio.result=studio.tune=studio.offset=studio.guess=studio.saved=0;
    studio.id=m==KALPANA?cm_get(CP_RAGA):SCHOOL_BASE;
    if (m==PROGRESS) return;
    if (m>=ECHO) { coach_start(); return; }
    studio.set=study_limit(record.set[m],0,drill_sets(m)-1);
    studio.row=study_limit(record.row[m],0,drill_rows(m,studio.set)-1);
    if (m==GEETHAM) studio.id=songs[studio.set].id;
    if (m==OCTAVES) studio.id=cm_get(CP_RAGA);
    if (m==ALANKARA || m==EAR) {
        if (m==EAR && next_question) studio.id=studio.choices[0];
        else for (int i=0;i<PRACTICE_MELAS;i++)
            if (practice_melas[i]==cm_get(CP_RAGA)) studio.id=practice_melas[i];
        studio.choices[0]=studio.id;
    }
    if (m==MATCH) studio.offset=(studio_random(2)?1:-1)*(20+2*studio_random(31));
    if (m==EAR) studio.target=studio.set=studio_random(8);
    if (m==IDENTIFY) {
        int base=studio_random(RAGA_N);
        for (int i=0;i<3;i++) studio.choices[i]=catalog[(base+i)%RAGA_N];
        studio.target=studio_random(3);
        studio.id=studio.choices[studio.target];
        studio.set=2+studio_random(RAGA_NPRAY-2);
    }
    if (m==KALPANA && record.visited[m][studio.set]) studio.id=record.raga;
    studio_play();
}

static void studio_save(void)
{
    int m=studio.mode;
    if (m<PROGRESS) {
        record.course=m;
        record.bpm=studio.bpm;
        if (!quiz(m)) {
            record.set[m]=studio.set;
            record.row[m]=studio.row;
            if (m==KALPANA) record.raga=studio.id;
            *rec_mark(m,studio.set)=1;
        }
    }
    studio.saved=record_store()==0?1:-1;
    ann_say(studio.saved>0?"SAVED":"FLASH ERROR",0,ANN_NOW);
}
/* Keep the concert numbering even when a course uses a subset. */
static int studio_raga(int m,int id,int delta)
{
    int pos=catalog_pos(id), dir=delta<0?-1:1;
    for (;delta;delta-=dir) {
        for (int i=0;i<RAGA_N;i++) {
            pos=(pos+dir+RAGA_N)%RAGA_N;
            id=catalog[pos];
            if (m==KALPANA || m==OCTAVES) break;
            int found=0;
            if (m==GEETHAM) {
                for (int j=0;j<GEETHAMS;j++) if (songs[j].id==id) {
                    studio.set=j;
                    found=1;
                    break;
                }
            } else for (int j=0;j<PRACTICE_MELAS;j++) found|=practice_melas[j]==id;
            if (found) break;
        }
    }
    return id;
}

enum { RESET_RAGA, RESET_ALL, RESET_SCORES, RESET_FACTORY, RESETS };
static void reset_input(uint32_t down,int d);
static int studio_input(uint32_t down,uint32_t keys)
{
    if (!studio.page) return 0;
    if (down&(1u<<B_REC)) {
        if (studio.page>=2) {
            studio_leave();
            studio.page=1;
            visit_page(CM_MENU);
        } else {
            studio_leave();
            visit_page(CM_CONCERT);
        }
        return 1;
    }
    int sel=study_limit(plat_enc(EN_SELECT),-100,100);
    int raga=study_limit(plat_enc(EN_PRESET),-100,100);
    int set=study_limit(plat_enc(EN_ALGO),-100,100);
    int tempo=study_limit(plat_enc(EN_K1),-100,100);
    int tune=study_limit(plat_enc(EN_K2),-100,100);
    int voice=plat_enc(EN_K4);
    if (voice) turn(CP_VOICE,voice,0);
    int jump=!!(down&(1u<<B_OCTUP))-!!(down&(1u<<B_OCTDN));
    if (studio.page==1) {
        if (down&(1u<<B_SAVE)) { studio_save(); return 1; }
        if (jump) {
            int row, g=group_of(studio.mode,&row);
            studio.mode=groups[(g+GROUPS+jump)%GROUPS].at[0];
        }
        if (sel) {
            int row, g=group_of(studio.mode,&row);
            for (;sel>0;sel--) {
                if (row+1<groups[g].n) ++row;
                else if (g+1<GROUPS) { ++g; row=0; }
            }
            for (;sel<0;sel++) {
                if (row) --row;
                else if (g) row=groups[--g].n-1;
            }
            studio.mode=groups[g].at[row];
            ann_say(courses[studio.mode],0,ANN_NOW);
        }
        if (down&(1u<<B_PLAY) && studio.mode==ABOUT) {
            studio.page=3;
            studio.row=0;
            about_turn(0);
        } else if (down&(1u<<B_PLAY) && studio.mode==RESET) {
            studio.page=4;
            studio.row=studio.set=studio.saved=0;
        } else if (down&(1u<<B_PLAY) && studio.mode==LESSONS) {
            navigate(1u<<B_LFO);
        } else if (down&(1u<<B_PLAY)) {
            if (studio.mode==RHYTHM) { seq_course=RHYTHM; seq_return=1; seq_layers=0; }
            studio_enter();
            ann_say(courses[studio.mode],0,ANN_NOW);
        }
        return 1;
    }
    if (studio.page==3) {
        int d=sel+set+jump+!!(down&(1u<<B_PLAY));
        if (d) about_turn(d);
        return 1;
    }
    if (studio.page==4) { reset_input(down,sel); return 1; }
    int m=studio.mode;
    if (down&(1u<<B_SAVE)) { studio_save(); return 1; }
    if (m==PROGRESS) {
        if (down&(1u<<B_PLAY)) {
            studio.page=4;
            studio.row=RESET_SCORES;
            studio.set=studio.saved=0;
        }
        return 1;
    }
    if (m>=ECHO) {
        coach_input(down,keys,sel,raga,set+jump,tempo,tune);
        return 1;
    }
    if (m==MATCH || m==IDENTIFY) raga=0;
    if (raga) {
        studio.id=studio_raga(m,studio.id,raga);
        if (m==EAR) studio.choices[0]=studio.id;
        if (m==GEETHAM) studio.row=0;
        ann_say("RAGA ",raga_get(studio.id)->name,ANN_NOW);
    }
    if (sel || set || tempo || tune || raga || down) studio.saved=0;
    studio.bpm=study_limit(studio.bpm+tempo,40,140);
    if (quiz(m)) {
        sel+=jump;
        if (raga || set) studio_play();
        if (down&(1u<<B_PLAY)) {
            if (studio.result) studio_new();
            else {
                int err=studio.offset+studio.tune;
                int ok=m==MATCH?(err>=-4 && err<=4):studio.target==studio.guess;
                studio.result=ok?1:-1;
                score(m,ok);
            }
            return 1;
        }
        if (!studio.result) {
            studio.guess=study_limit(studio.guess+sel,0,m==EAR?7:2);
            if (m==MATCH && tune) {
                studio.tune=study_limit(studio.tune+2*tune,-100,100);
                studio_play();
            }
        }
    } else {
        int flow=plat_enc(EN_K3);
        if (flow) {
            studio.flow=flow>0;
            cm_auto(studio.flow);
        }
        set+=jump;
        if (set) {
            int n=drill_sets(m);
            studio.set=(studio.set+n+set%n)%n;
            if (m==GEETHAM) studio.id=songs[studio.set].id;
            studio.row=0;
        }
        studio.row=study_limit(studio.row+sel,0,drill_rows(m,studio.set)-1);
        if (sel || set || raga) studio_play();
    }
    if (tempo) studio_play();
    return 1;
}
