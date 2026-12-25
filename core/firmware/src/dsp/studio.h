/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include "school.h"
#include "practice.h"
#include "repertoire.h"
#include "learning.h"

/* Shared by the score renderer and the audio thread. A row is one
 * avartana except for free listening prompts. Zero-based ladder indices. */
enum { MATCH, EAR, ALANKARA, GEETHAM, IDENTIFY, OCTAVES, KALPANA, PROGRESS, ECHO, GAP, CURVE, DAILY, SWARAJATI, VARNAM,
       LAKSHANA, COMPARE, GURU, KORVAI, ORNAMENT, MANODHARMA, RHYTHM, COURSE_COUNT };
typedef struct {
    int8_t notes[16];
    int n, holds, meter, jati;
} drill_t;
/* Stable catalogue IDs of complete seven-note parent scales. */
static const uint8_t practice_melas[]={SCHOOL_BASE,5,11,4,7,54,16,17,75,44,52,15,6,49,55,68,78,85,87,95,140,141,142,143,144,145,146,147};
#define PRACTICE_MELAS ((int)(sizeof practice_melas/sizeof *practice_melas))

/* One teaching line per entry. Digits index the actual raga ladder.
 * a..d descend below Sa. Commas extend a note without a new attack.
 * Editions and grouping choices are listed in docs/STUDIO.md. */
static const struct geetham {
    const char *name;
    int id, meter, jati, rows;
    const char *const *lines;
} songs[]={
    {"LAMBODARA",70,TALA_N+2,1,10,(const char *const[]){
        "345667","765434","134534","543210","0,1321","01210,",
        "134534","543210","0,1321","01210,"}},
    {"KUNDA GOURA",70,TALA_N+2,1,8,(const char *const[]){
        "543210","134534","577654","543210","0,1,1,","543210","013,21","01210,"}},
    {"VARA VEENA",1,TALA_N+2,1,19,(const char *const[]){
        "223,3,","435,5,","65443,","43221,","23454,","43221,",
        "22432,","32210,","222212","323,3,","22434,","435,5,",
        "476655","454443","234543","432210","012,2,","21321,","010210"}},
    {"KAMALAJADALA",5,TALA_N+4,0,6,(const char *const[]){
        "77765676545434","23445565434210","555222,34,3210",
        "1,,0,,,,,,,,,,","23434546545434","23445565434210"}},
    {"ANALEKARA",90,TALA_N+4,0,21,(const char *const[]){
        "6766545","5,54323","4454,43","3214443","3,34443","3,32343",
        "3210101","3230101","3343321","1012,2,","4345,5,","6654323",
        "4454,43","3214443","3,34443","3,32343","3210101","3230101",
        "3343321","1012,2,","4345,5,"}},
    {"RE RE SRI RAMA",39,TALA_N+4,0,21,(const char *const[]){
        "4,4334,","3210132","1100b10","1,,1,01","321100,","4334,4,",
        "4343211","3210100","0b10100","b0,bbbc","cdcb00,","1013211",
        "3213343","4,44,4,","4345778","A987877","7587877","57,5554",
        "434577,","7,75554","4343211"}},
    {"KERAYA NEERANU",70,TALA_N+4,0,10,(const char *const[]){
        "5665434","5543344","5565434","5543210","6776767","5543210",
        "5456,54","5543210","6776767","5543210"}},
    {"PADUMANABHA",70,TALA_N+4,0,28,(const char *const[]){
        "10a0,0,","321334,","6555434","5543210","10a0,0,","321334,",
        "6555434","5543210","4345656","7655654","5544,43","1334,4,",
        "5544,43","1,33210","6,65554","4,43210","56,5434","5543210",
        "56,5434","5543210","4345656","7655654","5544,43","1,34,,,",
        "5544,43","1,33210","6,65554","4,43210"}},
    {"KAMALA SULOCHANA",10,0,1,17,(const char *const[]){
        "65677,67","98766543","44456543","3434210,","0,a,0223","2343210,",
        "4,323,21","2,1a0,0,","44323321","221a0,0,","0212323,","46564567",
        "98766543","44456543","3434210,","0,a,0223","2343210,"}},
    {"MANDARA DHARARE",61,0,1,13,(const char *const[]){
        "7,64557,","5789A998","78776654","5543234,","24576654","55443210",
        "24455778","8BA98987","78776654","5543234,","24576654","55443210","7,64557,"}},
    {"SRI RAMACHANDRA",100,TALA_N,1,7,(const char *const[]){
        "21234,3212343,","45665436543210","01043421232210","11223322123433",
        "45566745678987","68798766534567","45476745342,10"}}
};
#define GEETHAMS ((int)(sizeof songs/sizeof *songs))
_Static_assert(GEETHAMS<=20,"expand saved progress before adding songs");   /* flower bytes run on into the unused SWARA EAR... IDENTIFY row */
static inline int daily_minutes(int set)
{
    static const int minutes[]={5,10,15,30};
    return minutes[set];
}

static inline drill_t daily_line(const raga_t *g,int block,int set)
{
    drill_t d={{0},8,0,0,1};
    int section=block/daily_minutes(set);
    if (!section) d.holds=254;
    else if (section==3) d.meter=TALA_ADI;
    else {
        int mode=section==1?SARALI:section==2?JANTA:DATU;
        int row=block%school_count(g,mode,0);
        d.holds=school_line(g,mode,0,row,d.notes);
    }
    return d;
}

/* Tala Master: the seven concert talas, then the seven Suladi talas in each of the five jatis (35),
 * chatusra first so the earlier sets keep their meaning. */
#define RHYTHM_SETS (TALA_N+35)
static inline int rhythm_meter(int set) { return set<TALA_N?set:TALA_N+(set-TALA_N)%7; }
static inline int rhythm_jati(int set)
{
    static const uint8_t order[]={1,0,2,3,4};
    return set<TALA_N?1:order[(set-TALA_N)/7];
}
static inline int rhythm_set(int tala,int jati)
{
    return tala<TALA_N?tala:TALA_N+7*(jati==1?0:jati==0?1:jati)+(tala-TALA_N)%7;
}
static inline int drill_sets(int mode)
{
    if (mode==SWARAJATI || mode==VARNAM) return PIECES;
    if (mode==ECHO) return 3+RAGA_NPRAY;
    if (mode==GAP || mode==CURVE || mode==GURU || mode==LAKSHANA) return RAGA_NPRAY;
    if (mode==COMPARE) return COMPARE_PAIRS;
    if (mode==KORVAI) return 5;
    if (mode==ORNAMENT) return OR_N;
    if (mode==MANODHARMA) return 4;
    if (mode==RHYTHM) return RHYTHM_SETS;
    if (mode==DAILY) return 4;
    return mode==ALANKARA?7:mode==GEETHAM?GEETHAMS:mode==OCTAVES?10:mode==KALPANA?6:1;
}
static inline int drill_rows(int mode,int set)
{
    if (mode==SWARAJATI || mode==VARNAM) return pieces[set].n;
    if (mode==RHYTHM || mode==CURVE || mode==ORNAMENT) return 3;
    if (mode==LAKSHANA) return 4;
    if (mode==COMPARE) return 12;
    if (mode==KORVAI) return 32;
    if (mode==MANODHARMA) return 6;
    return mode==ALANKARA?10:mode==GEETHAM?songs[set].rows:mode==OCTAVES?4+2*(set%5):1;
}

static inline drill_t drill_make(const raga_t *g,int mode,int set,int row)
{
    drill_t d={{0},8,0,0,1};
    const char *p=0;
    if (mode==RHYTHM) {
        d.meter=rhythm_meter(set);
        d.jati=rhythm_jati(set);
        d.n=pr_cycle(d.meter,d.jati,0).length;
        return d;
    }
    if (mode==DAILY) return daily_line(g,0,set);
    if (mode==ECHO && set<3) {
        raga_scale(g,0,d.notes,16);
        d.n=set+2;
        return d;
    }
    if (mode==KORVAI) {
        d.n=2*korvai_make(row,set).N;
        d.meter=korvai_talas[row/8%4];
        return d;
    }
    if (mode==ORNAMENT) { d.n=ornament_phrase(g,set,d.notes); return d; }
    if (mode==MANODHARMA) { d.n=manodharma_make(g,set,row,d.notes,&d.holds); return d; }
    if (mode==COMPARE) { d.n=raga_prayoga(g,row/2%RAGA_NPRAY,d.notes,RAGA_MAXPH); return d; }
    if (mode==LAKSHANA) { d.n=raga_prayoga(g,set,d.notes,RAGA_MAXPH); return d; }
    if (mode==GAP || mode==CURVE || mode==ECHO || mode==GURU) {
        d.n=raga_prayoga(g,mode==ECHO?set-3:set,d.notes,RAGA_MAXPH);
        return d;
    }
    if (mode==MATCH || mode==EAR) {
        d.n=2;
        d.notes[1]=mode==EAR?set:0;
        return d;
    }
    if (mode==IDENTIFY || mode==KALPANA) {
        d.n=raga_prayoga(g,set,d.notes,RAGA_MAXPH);
        if (mode==KALPANA) {
            /* Give the entire phrase one or two cycles. Lengthen its
             * resting note without inventing a shortcut in a vakra raga. */
            int n=d.n>8?16:8;
            while (d.n<n) {
                d.holds|=1<<d.n;
                d.notes[d.n]=d.notes[d.n-1];
                ++d.n;
            }
        }
        return d;
    }
    if (mode==ALANKARA) {
        static const char *const patterns[]={
            "01232101210123","0121010123","010123","012010123,",
            "0120123","01,2,0,12,3,3,","0123"};
        static const int jati[]={1,1,1,3,0,2,1};
        d.meter=TALA_N+set;
        d.jati=jati[set];
        p=patterns[set];
    } else if (mode==GEETHAM) {
        d.meter=songs[set].meter;
        d.jati=songs[set].jati;
        p=songs[set].lines[row];
    } else {
        /* Short and asymmetric ladders follow the printed route in each
         * direction. Extend a window into the adjacent register, keeping
         * the turn intact. Tie the last note to finish the Adi cycle. */
        if (g->n!=7 || raga_vakra(g)) {
            int lower=set>=5, last=drill_rows(mode,set)-1;
            int down=lower ^ (row==last || (row>1 && (row&1)));
            int count=raga_scale(g,down,d.notes,16);
            int start=0, shift=0;
            if (row==1) { count=1; d.notes[0]=lower?0:g->n; }
            else if (row>1 && row<last) {
                int reach=(last+1-row)/2;
                if (reach>=count) reach=count-1;
                if (row&1) start=count-1-reach;
                else count=reach+1;
                shift=lower?-g->n:g->n;
            }
            d.n=count-start<=8?8:16;
            for (int i=0;i<d.n;i++) {
                if (start+i<count) d.notes[i]=d.notes[start+i]+shift;
                else { d.notes[i]=d.notes[i-1]; d.holds|=1<<i; }
            }
            return d;
        }
        /* Upper extension by one note at each level. Reflect the
         * intervals about the octave for the lower register studies. */
        static const char *const reach[]={
            "56787654","56787787","56789878","56789A98","56789ABA"};
        int last=drill_rows(mode,set)-1;
        p=row==0?"01234567":row==1?"7,,,,,,,":row==last?"76543210":
          row%2?"78765434":reach[(last-1-row)/2];
    }
    d.n=0;
    for (;*p;p++) {
        int i=d.n++;
        if (*p==',') { d.holds|=1<<i; d.notes[i]=d.notes[i-1]; continue; }
        int l=*p>='a'?'a'-1-*p:*p>='A'?10+*p-'A':*p-'0';
        if (mode==ALANKARA) l=row<5?row+l:12-row-l;
        if (mode==OCTAVES && set>=5) l=7-l;
        d.notes[i]=l;
    }
    return d;
}
