/* SPDX-License-Identifier: GPL-3.0-only */
/* MATCH has no set markers. Use its reserved bytes
 * without changing the checksummed size or the old course indices. */
static int fix_dir=1;
static void compare_apply(void)
{
    studio.id=compare_pairs[studio.set][studio.tune?studio.target:studio.row&1];
}
/* A GURU question: a missed one comes back every other time; right answers raise the difficulty. */
static void guru_note(int ok)
{
    if (studio.hits) return;
    studio.hits=1;
    if (ok) {
        if (studio.fresh==2 && studio.nq) { for (int i=1;i<studio.nq;i++) studio.queue[i-1]=studio.queue[i]; --studio.nq; }
        if (++studio.streak>=3) { studio.streak=0; if (studio.level<2) ++studio.level; }
    } else {
        studio.streak=0;
        if (studio.level) --studio.level;
        uint16_t key=studio.id<<3|studio.set;
        for (int i=0;i<studio.nq;i++) if (studio.queue[i]==key) return;
        if (studio.nq<4) studio.queue[studio.nq++]=key;
    }
}
static void coach_restart(void)
{
    studio.result=studio.guess=studio.hits=studio.taps=0;
    studio.last_tap=-1;
    studio.saved=0;
    if (studio.mode==GURU) {
        studio.fresh=studio.nq && studio_random(2)?2:1;
        if (studio.fresh==2) { studio.id=studio.queue[0]>>3; studio.set=studio.queue[0]&7; }
        else studio.set=studio_random(RAGA_NPRAY);
    }
    if (studio.mode==COMPARE) {
        if (studio.tune) studio.target=studio_random(2);
        compare_apply();
    }
    if (studio.mode==ORNAMENT && studio.set<OR_JARU) {
        /* Walk the catalogue to a raga that carries this ornament. */
        for (int i=0;i<RAGA_N && ornament_swara(raga_get(studio.id),studio.set)<0;i++)
            studio.id=catalog[(catalog_pos(studio.id)+RAGA_N+fix_dir)%RAGA_N];
    }
    if (studio.mode==GAP || studio.mode==GURU) {
        const raga_t *g=raga_get(studio.id);
        drill_t d=drill_make(g,GAP,studio.set,0);
        studio.offset=studio_random(d.n);
        studio.target=studio_random(3);
        int answer=raga_note(g,d.notes[studio.offset]);
        int skip=1+studio_random(g->n-2);
        if (studio.mode==GURU) skip=studio.level==2?1:studio.level==1?(g->n>3?2:1):g->n/2;
        studio.choices[studio.target]=answer;
        studio.choices[(studio.target+1)%3]=(answer+skip)%g->n;
        studio.choices[(studio.target+2)%3]=(answer+skip+1)%g->n;
    }
    cm_drill(studio.id,studio.mode,studio.set,studio.row,
             studio.mode==DAILY?80:studio.bpm,studio.offset);
    if (studio.mode==ECHO && studio.flow) cm_auto(1);
}

static void coach_start(void)
{
    studio.id=cm_get(CP_RAGA);
    studio.set=studio.row=studio.offset=0;
    studio.level=studio.streak=studio.nq=0;
    fix_dir=1;
    if (studio.mode==SWARAJATI || studio.mode==VARNAM) {
        studio.set=studio.mode==VARNAM?2:0;
        studio.id=pieces[studio.set].id;
    }
    if (studio.mode==RHYTHM) {
        studio.set=rhythm_set(pr_get(PR_TALA),pr_get(PR_JATI));
        studio.bpm=study_limit(pr_get(PR_BPM),40,140);
    }
    if (studio.mode==CURVE) studio.offset=85;
    if (studio.mode==DAILY) studio.id=SCHOOL_BASE;
    coach_restart();
}

static void coach_award(void)
{
    score(studio.mode,1);
    studio.result=1;
}

static int same_section(const char *a,const char *b)
{
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}

static void coach_input(uint32_t down,uint32_t keys,int sel,int raga,int set,int tempo,int tune)
{
    int m=studio.mode,n=drill_sets(m);
    int play=!!(down&(1u<<B_PLAY));
    if (m==SWARAJATI || m==VARNAM) {
        int flow=plat_enc(EN_K3);
        if (flow) { studio.flow=flow>0; cm_auto(studio.flow); }
        studio.row=study_limit(cm_school_line(),0,pieces[studio.set].n-1);
        if (raga) {
            /* The swarajatis are pieces 0-1, the varnams the rest: PRESETS goes round within the group. */
            int first=m==VARNAM?2:0,count=m==VARNAM?PIECES-2:2;
            studio.set=first+((studio.set-first+raga)%count+count)%count;
            studio.id=pieces[studio.set].id;
            studio.row=0;
        }
        if (sel || set || tempo || tune || raga || play) {
            const piece_t *piece=&pieces[studio.set];
            while (set) {
                int dir=set>0?1:-1;
                const char *name=piece->rows[studio.row].section;
                do studio.row=(studio.row+dir+piece->n)%piece->n;
                while (same_section(name,piece->rows[studio.row].section));
                while (studio.row && same_section(piece->rows[studio.row].section,piece->rows[studio.row-1].section)) --studio.row;
                set-=dir;
            }
            studio.row=study_limit(studio.row+sel,0,piece->n-1);
            studio.bpm=study_limit(studio.bpm+tempo,40,140);
            studio.offset=study_limit(studio.offset+tune,0,1);
            coach_restart();
            if (studio.flow) cm_auto(1);
        }
        return;
    }
    int redo=0;
    if (m==ECHO) {
        int flow=plat_enc(EN_K3);
        if (flow) { studio.flow=flow>0; cm_auto(studio.flow); }
    }
    if (m==LAKSHANA && sel) {
        studio.row=study_limit(studio.row+sel,0,3);
        if (!(set || tempo || raga || play)) return;
    }
    if (m==COMPARE) {
        int q=plat_enc(EN_K3);
        if (q) { studio.tune=q>0; studio.result=0; redo=1; }
        if (sel && studio.tune) { if (!studio.result) studio.guess=study_limit(studio.guess+sel,0,1); }
        else if (sel) { studio.row^=1; redo=1; }
        if (raga) { studio.row=(studio.row&1)|2*(((studio.row>>1)+raga%RAGA_NPRAY+RAGA_NPRAY)%RAGA_NPRAY); raga=0; redo=1; }
        if (studio.tune && play) {
            if (!studio.result) {
                studio.result=studio.guess==studio.target?1:-1;
                if (studio.result>0) coach_award();
                return;
            }
            redo=1;
        }
    }
    if (m==KORVAI) {
        if (raga) { studio.row=(studio.row&7)|8*((studio.row/8+raga%4+4)%4); raga=0; redo=1; }
        if (sel) { studio.row=(studio.row&~7)|(((studio.row&7)+sel%8+8)%8); redo=1; }
    }
    if (m==MANODHARMA && sel) { studio.row=(studio.row+sel%6+6)%6; redo=1; }
    if (m==ORNAMENT && raga) fix_dir=raga<0?-1:1;
    if (m==RHYTHM) raga=0;
    if (m==DAILY) tempo=0;
    if (raga) studio.id=catalog[(catalog_pos(studio.id)+RAGA_N+raga%RAGA_N)%RAGA_N];
    if (m==CURVE || m==ORNAMENT) {
        int mode=plat_enc(EN_K3);
        studio.row=study_limit(studio.row+mode,0,2);
        studio.offset=study_limit(studio.offset+tune,0,100);
        if (mode) tune=1;
    } else if (m==RHYTHM && tune) studio.row=study_limit(studio.row+tune,0,2);
    else tune=0;
    studio.bpm=study_limit(studio.bpm+tempo,40,140);
    if (set || tempo || tune || raga || redo) {
        studio.set=(studio.set+n+set%n)%n;
        coach_restart();
        return;
    }
    if (!keys && !play && !sel && m!=DAILY) return;
    const raga_t *g=raga_get(studio.id);
    drill_t d=drill_make(g,m,studio.set,studio.row);
    int step=cm_lesson_step();
    if (m==GAP || m==GURU) {
        if (!studio.result) {
            studio.guess=study_limit(studio.guess+sel,0,2);
            if (play) {
                int ok=studio.guess==studio.target;
                if (m==GURU) guru_note(ok);
                if (ok) coach_award();
                else studio.result=-1;
            }
            return;
        }
    } else if (m==ECHO && keys && step>=d.n && studio.result<=0) {
        int k=0;
        while (!(keys&(1u<<k))) ++k;
        /* The swara's white key (keymap.h), in any register. */
        int kl=key_swara(k,0,g);
        int l=d.notes[studio.guess];
        if (kl>-100 && raga_note(g,kl)==raga_note(g,l)) {
            cm_reply(l,raga_phrase_variant(g,d.notes,d.n,studio.guess));
            studio.result=0;
            if (++studio.guess==d.n) coach_award();
        } else { studio.result=-1; cm_reply(RAGA_NONE,0); }
    } else if (m==RHYTHM && keys) {
        int phase=cm_school_phase();
        int tick=(step+(phase>50))%(3*d.n);
        if (tick==studio.last_tap && plat_ms()-studio.tap_ms<240) return;
        studio.last_tap=tick;
        studio.tap_ms=plat_ms();
        studio.result=phase<=15 || phase>=85?1:phase>50?-1:-2;
        if (studio.taps>=999) studio.hits=studio.taps=0;
        ++studio.taps;
        if (studio.result==1 && ++studio.hits%d.n==0) coach_award();
    } else if (m==KORVAI && keys) {
        korvai_t kv=korvai_make(studio.row,studio.set);
        int phase=cm_school_phase(),cand=(step+(phase>50))%(4*kv.N);
        if (!cand) cand=4*kv.N;
        if (cand<=2*kv.N) { studio.result=-4; return; }
        if (cand==studio.last_tap && plat_ms()-studio.tap_ms<240) return;
        studio.last_tap=cand;
        studio.tap_ms=plat_ms();
        studio.result=phase>15 && phase<85?(phase>50?-1:-2):korvai_round_at(&kv,cand)?1:-3;
        if (studio.taps>=999) studio.hits=studio.taps=0;
        ++studio.taps;
        if (studio.result==1 && ++studio.hits>=kv.strokes+1) { studio.hits=0; coach_award(); }
    } else if (m==DAILY && !studio.result && cm_school_line()>=5*daily_minutes(studio.set)) {
        coach_award();
    }
    if (play && (m==LAKSHANA || m==MANODHARMA || m==ORNAMENT || (m==COMPARE && !studio.tune)) && step>=d.n) coach_award();
    if (play) {
        if ((m==GAP || m==GURU) && studio.result<0) {
            studio.result=0;
            cm_drill(studio.id,m,studio.set,0,studio.bpm,studio.offset);
            return;
        }
        if ((m==ECHO || m==GAP) && studio.result>0) studio.set=(studio.set+1)%n;
        coach_restart();
    }
}
