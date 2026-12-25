/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include "raga.h"

/* One eight-swara study at a time. Straight ladders use degree patterns.
 * For directional ragas keep the actual scale order, even across a turn. */
enum { SARALI, JANTA, DATU, BOOK, BOOK_JANTA, BOOK_DATU };
#define SCHOOL_BASE 12
#define BOOK_PRINTED 13                   /* Saraliswaramulu as printed; then the sets only the SARALI edition has */
static const uint8_t book_more[]={1,2,5,6,12};

static inline int school_sets(const raga_t *g,int mode)
{
    if (mode>BOOK) mode-=BOOK;
    if (raga_vakra(g)) return 1;
    if (mode==BOOK) return BOOK_PRINTED+(int)sizeof book_more;
    return mode==SARALI ? 14 : mode==JANTA ? 13 : 5;
}

static inline int school_count(const raga_t *g,int mode,int ex)
{
    int book=mode>=BOOK;
    if (mode>BOOK) mode-=BOOK;
    if (raga_vakra(g)) {
        int8_t path[24];
        int n=raga_scale(g,0,path,24)+raga_scale(g,1,path,24)-2;
        int rows=mode==DATU ? n : (n+(mode==JANTA?3:7))/(mode==JANTA?4:8);
        /* Complete a printed pair on the same cyclic raga path. */
        return rows+(book && (rows&1));
    }
    if (mode==SARALI || mode==BOOK) return ex ? 4 : 2;
    if (mode==JANTA && ex==12) return 8*(g->n-2);
    if (mode==DATU && ex>=3) return 2*(g->n-2);
    if (mode==JANTA && ex<2) return ex ? 2*(g->n-2) : 4;
    return 4*(g->n-2);
}

/* Degrees from Sa, or mirrored from tara Sa. A dash extends the
 * preceding attack for one more subdivision. Return a mask of holds. */
static inline unsigned school_line(const raga_t *g,int mode,int ex,int line,int8_t out[8])
{
    int n=g->n, down=0;
    if (mode>BOOK) mode-=BOOK;
    if (mode==BOOK && ex>=BOOK_PRINTED) { mode=SARALI; ex=book_more[ex-BOOK_PRINTED]; }
    if (raga_vakra(g)) {
        int8_t path[48];
        int m=raga_scale(g,0,path,24)-1;
        m+=raga_scale(g,1,path+m,24)-1;
        /* Begin the interval studies at the largest natural skip. */
        int start=0;
        if (mode==DATU) {
            float best=0;
            for (int i=0;i<m;i++) {
                float gap=raga_cents(g,path[i+1])-raga_cents(g,path[i]);
                if (gap<0) gap=-gap;
                if (gap>best) best=gap,start=i;
            }
        }
        for (int i=0;i<8;i++) {
            /* Frame the interval with paired attacks, then follow its
             * resolution through four more swaras without a forced skip. */
            int j=mode==JANTA ? line*4+i/2 :
                  mode==DATU ? start+line+(i<4 ? i/2 : i-2) : line*8+i;
            out[i]=path[j%m];
        }
        return 0;
    }
    static const char ascent[]="01234567", pairs[]="00112233";
    static const char turns[][9]={
        "01010123","01201201","01230123","01234-01",
        "01234501","0123456-","01234321","01234354"
    };
    static const char endings[][4][9]={
        {"01234-23","4---4---","23456543","23423210"},
        {"7-656-54","5-434-4-","23456543","23423210"},
        {"77656654","55434-4-","23456543","23423210"},
        {"01212-23","434-545-","34545654","34543210"},
        {"01234-4-","554-334-","567-7654","76543210"}
    };
    /* Saraliswaramulu. The first eight sets and the last have a mirrored
     * descent. The middle four share material with the earlier edition. */
    static const char book_turns[][9]={
        "01230101","01230123","01231234","01234354",
        "01234321","01234-01","01234-4-","01230321"
    };
    static const char janta[][9]={
        "00112211","00100101","00112012","00-11-22","0-01-122",
        "00011122","0-12-012","01-2-012","0-1-2012","00332211"
    };
    static const char datu[][2][9]={
        {"00331122","00112233"},{"03231201","02120123"},{"01021213","03210123"}
    };
    int base=0;
    const char *pattern;
    if (mode==BOOK) {
        if (ex>=8 && ex<=11) {
            static const unsigned char ending[]={4,0,2,1};
            pattern=ex==8 && !line ? "01234-43" : endings[ending[ex-8]][line];
        } else {
            down=ex ? line>=2 : line==1;
            pattern=ex && !(line%2) ? book_turns[ex==12?7:ex-1] : ascent;
        }
    } else if (mode==SARALI) {
        down=ex ? line>=2 && ex<9 : line==1;
        if (ex>=9) pattern=endings[ex-9][line];
        else pattern=ex && !(line%2) ? turns[ex-1] : ascent;
    } else if (mode==JANTA && !ex) {
        pattern=pairs;
        base=4*(line%2);
        down=line>=2;
    } else {
        /* Additional Saamaveda studies. Each four-degree window lasts
         * four lines in Janta 13 and a single line in Datu 4 and 5. */
        int span=mode==JANTA ? (ex==1 ? 1 : ex==12 ? 4 : 2) : (ex>=3 ? 1 : 2);
        int window=line/span;
        base=window%(n-2);
        down=window>=n-2;
        if (mode==DATU && ex>=3) pattern=ex==3 ? "03210123" : "32120123";
        else if (mode==DATU) pattern=datu[ex][line%2];
        else if (ex==12) {
            static const char mixed[][9]={"00110022","00332211","00112012","00112233"};
            pattern=mixed[line%4];
        }
        else pattern=ex==1 || line%2 ? pairs : janta[ex-2];
    }
    unsigned held=0;
    for (int i=0;i<8;i++) {
        /* In a five- or six-note scale the first run reaches Sa early.
         * Sustain it to the bar instead of changing direction twice. */
        if (pattern[i]=='-' || (mode==BOOK && ex==0 && i>n)) {
            out[i]=out[i-1];
            held|=1u<<i;
        } else {
            int x=base+pattern[i]-'0';
            if (x>n) x=2*n-x;
            out[i]=down?n-x:x;
        }
    }
    return held;
}
