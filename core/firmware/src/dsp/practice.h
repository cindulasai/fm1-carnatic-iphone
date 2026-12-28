/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
#include "tala.h"

enum { PR_DRONE=1, PR_TALAM=2, PR_PAUSE=4 };
enum {
    PR_PITCH, PR_FINE, PR_SPEED, PR_LEVEL, PR_FIRST, PR_BOX,
    PR_GAIN, PR_CENTS=PR_GAIN+4, PR_STYLE=PR_CENTS+4, PR_TOUCH, PR_NOISE, PR_VARY,
    PR_BODY, PR_WARM, PR_WIDTH, PR_SPACE, PR_AIR, PR_REED, PR_PUMP, PR_BEAT,
    PR_BPM, PR_TALA, PR_NADAI, PR_VOLUME, PR_CLICK, PR_ACCENT, PR_SUB, PR_TREBLE, PR_JATI,
    PR_LINK, PR_COUNT
};
typedef struct { int16_t v[PR_COUNT]; } practice_t;
typedef struct { int beat, sub, string, phase; float flash, ring[4]; } practice_meter_t;
extern volatile practice_meter_t pr_meter;
int pr_get(int id);
int pr_default(int id);
void pr_set(int id, int value);
void pr_switch(int mode);
void vx_practice(float *l, float *r, int n, int mode, const practice_t *p);
void vx_link(const practice_t *p);
static inline int pr_div(int i)
{
    static const int div[] = {1,2,3,4,5,7,9};
    return div[i];
}
static inline int pr_laghu(int j) { return pr_div(j+2); }

/* Both display and clock walk the same anga boundaries. */
typedef struct { const char *name; int length, start, action; } pr_cycle_t;
static inline pr_cycle_t pr_cycle(int id, int jati, int beat)
{
    pr_cycle_t c = {0};
    if (id<TALA_N || id==TALA_ATA) {
        const tala_t *t=tala_get(id);
        c.name=t->name;
        c.length=t->aksharas;
        c.action=t->kriya[beat%c.length];
        for (int a=0,i=0;i<t->nangas;i++) {
            if (a==beat) c.start=1;
            a+=t->anga[i];
        }
    } else {
        static const char *const names[]={"DHRUVA","MATYA","RUPAKA","JHAMPA","TRIPUTA","ATA","EKA"};
        static const char form[][5]={"LDLL","LDL","DL","LAD","LDD","LLDD","L"};
        c.name=names[id-TALA_N];
        for (const char *s=form[id-TALA_N];*s;s++) {
            int len=*s=='L'?pr_laghu(jati):*s=='D'?2:1;
            if (beat>=c.length && beat<c.length+len) {
                c.start=beat==c.length;
                c.action=c.start?K_BEAT:*s=='D'?K_WAVE:K_FINGER;
            }
            c.length+=len;
        }
    }
    return c;
}
static inline float pr_gap(const int16_t *v,int s)
{
    if (v[PR_STYLE]==1) return s==3?3.f:1.f;
    if (v[PR_STYLE]==2) return 1.f;
    return s==0 || s==3?2.f:1.f;
}
