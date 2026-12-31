/* SPDX-License-Identifier: GPL-3.0-only */
#include "../dsp/studio.h"

static const char *const courses[]={"SHRUTI MATCH","SWARA EAR","ALANKARA","GEETHAM",
                                    "RAGA QUIZ","OCTAVES","KALPANASWARA","PROGRESS",
                                    "PHRASES","MISSING SWARA","GAMAKA","DAILY","SWARAJATI","VARNAM",
                                    "LAKSHANA","COMPARE","ADAPTIVE GURU","KORVAI","GAMAKA CLASS","MANODHARMA","TALA MASTER","ABOUT","RESET","SARALI + JANTA","HELP & SECRETS","MY MUSIC"};
#define ABOUT COURSE_COUNT                 /* the list's last entry, not a course: about_ui.h, studio.page 3 */
#define RESET (COURSE_COUNT+1)             /* before it, not a course either: reset_ui.h, studio.page 4 */
#define LESSONS (COURSE_COUNT+2)           /* the lesson book */
#define MUSIC (COURSE_COUNT+4)             /* what has been heard and practised: stats_ui.h, studio.page 7 */
#define HELP (COURSE_COUNT+3)              /* the list's first entry, a click left of the lesson book: help_ui.h, studio.page 6 */
/* The list as it is shown. Course numbers, and with them the saved progress, keep their old order. */
static const struct { const char *name; uint8_t n, at[7]; } groups[]={
    {"HELP",1,{HELP}},
    {"FOUNDATIONS",7,{LESSONS,MATCH,OCTAVES,ALANKARA,CURVE,ORNAMENT,DAILY}},
    {"EAR",7,{ECHO,EAR,GAP,IDENTIFY,COMPARE,LAKSHANA,GURU}},
    {"RHYTHM",2,{RHYTHM,KORVAI}},
    {"REPERTOIRE",5,{GEETHAM,SWARAJATI,VARNAM,KALPANA,MANODHARMA}},
    {"MORE",4,{MUSIC,PROGRESS,RESET,ABOUT}},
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
/* Where each practice was left, kept by itself (places_keep) and so there again after a power-off. */
typedef struct {
    uint8_t set,row;
    uint8_t raga;                          /* the one chosen in the lesson, + 1; 0: it follows the concert's */
    uint8_t x;                             /* the lesson's own: COMPARE's quiz, CURVE's and ORNAMENT's depth, a varnam's speed, GURU's level */
    uint8_t bpm,how;                       /* how: the instrument + 1 (0: the singer), 32 goes on by itself, 128 begun */
} place_t;
struct places {
    place_t at[COURSE_COUNT];
    uint8_t series,ex,line,raga,speed,part,bpm,how;      /* the lesson book */
    uint8_t last,back,singer;              /* the list's entry; SEQ goes back into it (2, IN_SCHOOL); the lessons' singer */
    uint32_t sum;
};
static struct places places EN_POOL, places_kept EN_POOL;
#define IN_SCHOOL 5                        /* studio_return: in the lesson book (1 to 4, and 6, are studio.page) */
_Static_assert(sizeof record+sizeof places<=256,"the notes after them (plat_store_note)");
static struct studio_state {
    int page,mode,set,row,id,flow,bpm,guess,target,choices[3],tune,offset,result,saved;
    int hits,taps,last_tap,level,streak,nq,fresh;
    int own,from;                         /* the raga chosen in the lesson + 1, 0 none; the concert's when it opened */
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

static uint32_t tempo_at;                  /* K1 turned in a lesson: its tempo, 1.5 s, where the hint is */
static const char *tempo_shown(int bpm,const char *hint)
{
    static char a[]="K1 TEMPO 000 BPM";
    if (cm_held()) return "PAUSED   PLAY GOES ON";
    if (!tempo_at || (int32_t)(plat_ms()-tempo_at)>=1500) return hint;
    a[9]=(char)(bpm>99?'0'+bpm/100:' ');
    a[10]=(char)('0'+bpm/10%10);
    a[11]=(char)('0'+bpm%10);
    return a;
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
static void help_go(int);
static void help_input(uint32_t,uint32_t);
static int lesson_raga(void)               /* the lesson open has a raga of its own to turn; elsewhere SCL shows and turns the concert's */
{
    int m=studio.mode;
    return studio.page==2 && m!=MATCH && m!=IDENTIFY && m!=PROGRESS && m!=RHYTHM && m!=KORVAI;
}
static int follows(int m)                 /* its raga is the concert's until one is chosen in it */
{
    return m==EAR || m==ALANKARA || m==OCTAVES || m==KALPANA ||
           (m>=ECHO && m!=DAILY && m!=SWARAJATI && m!=VARNAM && m!=COMPARE && m!=KORVAI && m!=RHYTHM);
}
static void raga_own(void)                 /* PRESETS in a lesson; back on the concert's, it follows again */
{
    studio.own=studio.id==(studio.mode==DAILY?SCHOOL_BASE:cm_get(CP_RAGA))?0:studio.id+1;
}
static void studio_enter(void)
{
    int m=studio.mode;
    if (m==RHYTHM) lesson_bpm=studio.bpm;
    if (follows(m) && !courses_saved[m].own && courses_saved[m].from!=cm_get(CP_RAGA)) courses_saved[m].page=0;
    if (m!=PROGRESS && courses_saved[m].page) {
        uint32_t seed=studio.seed;
        studio=courses_saved[m];
        studio.seed=seed;
        visit_page(CM_REC+m);
    } else {
        const place_t *p=&places.at[m];
        studio.flow=m!=PROGRESS && p->how&32;
        studio.own=m==PROGRESS?0:p->raga;
        studio.from=cm_get(CP_RAGA);
        studio.page=2;
        studio.result=0;
        if (m!=PROGRESS) studio.bpm=p->bpm?p->bpm:record.bpm;      /* (never the last lesson's) */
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
static uint32_t places_sum(const struct places *p)
{
    uint32_t sum=7;
    for (unsigned i=0;i<offsetof(struct places,sum);i++) sum=sum*31+((const uint8_t *)p)[i];
    return sum;
}
static void places_take(void)              /* where the practice is now */
{
    int m=studio.mode;
    if (studio.page==2 && m!=PROGRESS) {
        place_t *p=&places.at[m];
        if (!quiz(m) && m!=GURU) { p->set=(uint8_t)studio.set; p->row=(uint8_t)studio.row; }     /* (theirs are drawn) */
        if (m==ORNAMENT && studio.own) studio.own=studio.id+1;       /* (it walked on to a raga with that ornament) */
        p->raga=(uint8_t)studio.own;
        p->x=(uint8_t)(m==COMPARE?studio.tune:m==GURU?studio.level:m==CURVE || m==ORNAMENT || m==SWARAJATI || m==VARNAM?studio.offset:0);
        p->bpm=(uint8_t)studio.bpm;
        p->how=(uint8_t)(128|(studio.flow?32:0)|(melodic_lesson(CM_REC+m)?lesson_voice():0));
    }
    if (study.active) {
        places.series=(uint8_t)study.mode;
        places.ex=(uint8_t)study.ex;
        places.line=(uint8_t)study.line;
        places.raga=(uint8_t)study.current;
        places.speed=(uint8_t)study.speed;
        places.part=(uint8_t)study.part;
        places.bpm=(uint8_t)study.bpm;
        places.how=(uint8_t)(128|(study.flow?32:0)|lesson_voice());
    }
    places.last=(uint8_t)studio.mode;
    int back=studio.page?studio.page:study.active?IN_SCHOOL:studio_return;
    places.back=(uint8_t)(back==2 || back==IN_SCHOOL?back:0);
    places.singer=(uint8_t)singer_index;
}
struct lesson_file { struct record record; struct places places; };
static int place_at;                       /* the byte the last note was for, -1 none: place_note */
static int record_store(void)
{
    struct lesson_file f;
    places_take();
    record.sum=record_sum(&record);
    places.sum=places_sum(&places);
    f.record=record;
    f.places=places;
    int rc=plat_store_save(OBJ_SCENE3,&f,sizeof f);
    place_at=-1;                           /* (its notes start again) */
    if (!rc) places_kept=places;
    return rc;
}
/* A change of place is two notes beside the record: which byte (0x2000 + it), then its value (0x4000 + it); the same
 * byte again needs only the second. No erase, so the sound goes on. */
static void place_note(uint32_t v)
{
    if (v>=0x4000) { if (place_at>=0 && place_at<(int)offsetof(struct places,sum)) ((uint8_t *)&places)[place_at]=(uint8_t)v; }
    else if (v>=0x2000) place_at=(int)(v&0x1FFF);
}
static void places_keep(uint32_t now)      /* 2 s after the last change; a byte a frame */
{
    static struct places seen EN_POOL;
    static uint32_t since;
    const uint8_t *p=(const uint8_t *)&places;
    places_take();
    if (memcmp(&seen,&places,offsetof(struct places,sum))) {
        seen=places;
        since=now;
    } else if (now-since>=2000u) {
        for (int i=0;i<(int)offsetof(struct places,sum);i++) {
            if (p[i]==((uint8_t *)&places_kept)[i]) continue;
            int bad=place_at!=i && plat_store_note(OBJ_SCENE3,0x2000u+(uint32_t)i);
            place_at=i;
            /* shortcut: the notes full in one sitting (448 places at least, over an hour of lines that go on by
             * themselves): one erase, a short gap in the sound; a second sector would avoid it. */
            if ((bad || plat_store_note(OBJ_SCENE3,0x4000u+p[i])) && record_store())
                places_kept=places;                              /* (a flash that fails would fail again) */
            ((uint8_t *)&places_kept)[i]=p[i];
            break;
        }
    }
}
/* A quiz answer or a flower: the course <<1, right or not. */
static void score_add(uint32_t v)
{
    if (v>=0x2000) { place_note(v); return; }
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
static void places_open(int old)           /* what was read, into the lessons; old: a save from before there were places */
{
    if (old) {
        memset(&places,0,sizeof places);
        for (int m=0;m<PROGRESS;m++) { places.at[m].set=record.set[m]; places.at[m].row=record.row[m]; }
        if (record.set[KALPANA]<10 && record.visited[KALPANA][record.set[KALPANA]]) places.at[KALPANA].raga=(uint8_t)(record.raga+1);
        places.last=record.course==255?LESSONS:record.course;
        places.singer=(uint8_t)singer_index;
    }
    for (int m=0;m<=COURSE_COUNT;m++) {    /* (a note lost or torn must not open anything odd) */
        uint8_t *how=m<COURSE_COUNT?&places.at[m].how:&places.how, *raga=m<COURSE_COUNT?&places.at[m].raga:&places.raga;
        uint8_t *bpm=m<COURSE_COUNT?&places.at[m].bpm:&places.bpm;
        int v=(*how&31)-1;
        if (v>=0 && (v>=VX_NLEAD || vx_singer(v) || voice_order[voice_pos(v)]!=v)) *how&=(uint8_t)~31;
        if (*raga>RAGA_N) *raga=0;
        if (*bpm && (*bpm<40 || *bpm>140)) *bpm=60;
        overrides[m<COURSE_COUNT?CM_REC+m:CM_LFO]=*how&31;
    }
    if (places.last>MUSIC) places.last=LESSONS;
    if (places.last==PROGRESS || places.last>=COURSE_COUNT) places.back=places.back==IN_SCHOOL?IN_SCHOOL:0;
    singer_use(places.singer&3);
    studio.mode=places.last;
    studio_return=places.back==2 || places.back==IN_SCHOOL?places.back:0;
    if (places.how&128) {
        study.mode=places.series%3;
        study.ex=places.ex;
        study.line=places.line;
        study.current=places.raga;
        study.speed=study_limit(places.speed,0,2);
        study.part=places.part%3;
        study.bpm=places.bpm?places.bpm:60;
        study.flow=!!(places.how&32);
    }
}
static void studio_init(void)
{
    struct lesson_file f;
    uint32_t used=100;
    int n=plat_store_load(OBJ_SCENE3,&f,sizeof f), old=1;
    const struct record *p=&f.record;
    place_at=-1;
    if (n<(int)sizeof f.record || p->magic!=0x31555453 ||
        p->sum!=record_sum(p) || (p->course>=PROGRESS && p->course!=255) || p->bpm<40 || p->bpm>140 || p->raga>=RAGA_N)
        record=(struct record){.magic=0x31555453,.bpm=60,.course=255};
    else {
        record=*p;
        old=n!=(int)sizeof f || f.places.sum!=places_sum(&f.places);
        if (!old) places=f.places;
        plat_store_noted(OBJ_SCENE3,&used,score_add);
    }
    studio.page=0;
    studio.bpm=record.bpm;
    studio.seed=plat_ms()|1;
    places_open(old);
    places_kept=places;
    if (old || used>50) record_store();    /* (its erase now, before there is sound: a lesson never needs one) */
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
    studio.set=study_limit(places.at[m].set,0,drill_sets(m)-1);
    studio.row=study_limit(places.at[m].row,0,drill_rows(m,studio.set)-1);
    if (m==GEETHAM) studio.id=songs[studio.set].id;
    if (m==OCTAVES) studio.id=cm_get(CP_RAGA);
    if (m==ALANKARA || m==EAR) {
        if (m==EAR && next_question) studio.id=studio.choices[0];
        else for (int i=0;i<PRACTICE_MELAS;i++)
            if (practice_melas[i]==cm_get(CP_RAGA)) studio.id=practice_melas[i];
    }
    if (studio.own && follows(m) && !(m==EAR && next_question)) studio.id=studio.own-1;
    if (m==EAR) studio.choices[0]=studio.id;
    if (m==MATCH) studio.offset=(studio_random(2)?1:-1)*(20+2*studio_random(31));
    if (m==EAR) studio.target=studio.set=studio_random(8);
    if (m==IDENTIFY) {
        int base=studio_random(RAGA_N);
        for (int i=0;i<3;i++) studio.choices[i]=catalog[(base+i)%RAGA_N];
        studio.target=studio_random(3);
        studio.id=studio.choices[studio.target];
        studio.set=2+studio_random(RAGA_NPRAY-2);
    }
    studio_play();
}

static void studio_save(void)
{
    int m=studio.mode;
    if (m<PROGRESS) {
        if (!quiz(m)) *rec_mark(m,studio.set)=1;      /* the bookmark; the place is kept by itself */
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

enum { RESET_RAGA, RESET_ALL, RESET_SCORES, RESET_MUSIC, RESET_FACTORY, RESETS };
static void reset_input(uint32_t down,int d);
static void music_input(uint32_t down,int d);
static int studio_input(uint32_t down,uint32_t keys)
{
    if (!studio.page) return 0;
    if (down&(1u<<B_SEQ)) {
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
    int flow=plat_enc(EN_K3);              /* (read on every page, or its clicks would wait for the concert's sruti) */
    int voice=plat_enc(EN_K4);
    if (voice && melodic_lesson(voice_page)) turn(CP_VOICE,voice,0);   /* (elsewhere it is the concert's instrument) */
    if (tempo) tempo_at=plat_ms()|1u;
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
        } else if (down&(1u<<B_PLAY) && studio.mode==HELP) {
            studio.page=6;
            help_go(0);
        } else if (down&(1u<<B_PLAY) && studio.mode==MUSIC) {
            studio.page=7;
            studio.row=0;
            music_input(0,0);
        } else if (down&(1u<<B_PLAY) && studio.mode==RESET) {
            studio.page=4;
            studio.row=studio.set=studio.saved=0;
        } else if (down&(1u<<B_PLAY) && studio.mode==LESSONS) {
            school_open();
        } else if (down&(1u<<B_PLAY)) {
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
    if (studio.page==7) { music_input(down,sel+set+jump); return 1; }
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
        coach_input(down,keys,sel,raga,set+jump,tempo,tune,flow);
        return 1;
    }
    if (m==MATCH || m==IDENTIFY) raga=0;
    if (raga) {
        studio.id=studio_raga(m,studio.id,raga);
        raga_own();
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
                studio.tune=study_limit(studio.tune+2*tune,-100-(studio.offset<0?studio.offset:0),100-(studio.offset>0?studio.offset:0));   /* (the sound bends 100 cents at most) */
                studio_play();
            }
        }
    } else {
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
