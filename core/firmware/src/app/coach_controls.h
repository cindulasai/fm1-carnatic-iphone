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
static int guru_raga(void) { return studio.own?studio.own-1:cm_get(CP_RAGA); }   /* the raga chosen; a missed question brings its own */
static int guru_new;                       /* the raga or the phrase turned: a new question, none that was missed */
static void coach_restart(void)
{
    studio.result=studio.guess=studio.hits=studio.taps=0;
    studio.last_tap=-1;
    studio.saved=0;
    if (studio.mode==GURU) {
        studio.fresh=studio.nq && !guru_new && studio_random(2)?2:1;
        guru_new=0;
        if (studio.fresh==2) { studio.id=studio.queue[0]>>3; studio.set=studio.queue[0]&7; }
        else { studio.id=guru_raga(); studio.set=studio_random(RAGA_NPRAY); }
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
    int m=studio.mode, piece=m==SWARAJATI || m==VARNAM;
    const place_t *p=&places.at[m];
    int begun=p->how&128;
    studio.id=studio.own?studio.own-1:m==DAILY?SCHOOL_BASE:cm_get(CP_RAGA);
    studio.set=study_limit(p->set,m==VARNAM?2:0,m==SWARAJATI?1:drill_sets(m)-1);
    studio.row=study_limit(p->row,0,drill_rows(m,studio.set)-1);
    studio.level=m==GURU?study_limit(p->x,0,2):0;
    studio.tune=m==COMPARE && p->x;
    studio.offset=(m==CURVE || m==ORNAMENT) && !begun?85:m==CURVE || m==ORNAMENT?study_limit(p->x,0,100):piece && p->x;
    studio.streak=studio.nq=0;
    fix_dir=1;
    if (piece) studio.id=pieces[studio.set].id;
    if (m==RHYTHM && !begun) {
        studio.set=rhythm_set(pr_get(PR_TALA),pr_get(PR_JATI));
        studio.bpm=study_limit(pr_get(PR_BPM),40,140);
    }
    coach_restart();
    if (piece && studio.flow) cm_auto(1);
}

static void coach_award(void)
{
    score(studio.mode,1);
    studio.result=1;
}

static int daily_done(void) { return !studio.last_tap && cm_school_line()>=5*daily_minutes(studio.set); }

static int play_answers(void)              /* PLAY checks an answer, asks the next, or begins again what is over; elsewhere it pauses */
{
    int m=studio.mode;
    if (study.active) return cm_book_done();
    return quiz(m) || m==PROGRESS || m==GAP || m==GURU || (m==COMPARE && studio.tune) || (m==ECHO && studio.result>0) ||
           (m==DAILY && daily_done());
}

static void coach_heard(void)              /* paused in one's own turn: a flower, once */
{
    int m=studio.mode;
    if (!study.active && !studio.result && (m==LAKSHANA || m==MANODHARMA || m==ORNAMENT || m==COMPARE) &&
        cm_lesson_step()>=drill_make(raga_get(studio.id),m,studio.set,studio.row).n) coach_award();
}

static int same_section(const char *a,const char *b)
{
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}

static void coach_input(uint32_t down,uint32_t keys,int sel,int raga,int set,int tempo,int tune,int k3)
{
    int m=studio.mode,n=drill_sets(m);
    int play=!!(down&(1u<<B_PLAY));
    if (m==SWARAJATI || m==VARNAM) {
        if (k3) { studio.flow=k3>0; cm_auto(studio.flow); }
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
        if (k3) { studio.flow=k3>0; cm_auto(studio.flow); }
    }
    if (m==LAKSHANA && sel) {
        studio.row=study_limit(studio.row+sel,0,3);
        if (!(set || tempo || raga || play)) return;
    }
    if (m==COMPARE) {
        if (k3) { studio.tune=k3>0; studio.result=0; redo=1; }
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
        if (sel && !korvai_only(studio.row,studio.set)) { studio.row=(studio.row&~7)|(((studio.row&7)+sel%8+8)%8); redo=1; }
    }
    if (m==MANODHARMA && sel) { studio.row=(studio.row+sel%6+6)%6; redo=1; }
    if (m==ORNAMENT && raga) fix_dir=raga<0?-1:1;
    if (m==RHYTHM) raga=0;
    if (m==DAILY) tempo=0;
    if (m==GURU && (raga || set)) { guru_new=1; studio.id=guru_raga(); }
    if (raga) {
        studio.id=catalog[(catalog_pos(studio.id)+RAGA_N+raga%RAGA_N)%RAGA_N];
        raga_own();
    }
    if (m==CURVE || m==ORNAMENT) {
        studio.row=study_limit(studio.row+k3,0,2);
        studio.offset=study_limit(studio.offset+tune,0,100);
        if (k3) tune=1;
    } else if (m==RHYTHM && tune) studio.row=study_limit(studio.row+tune,0,2);
    else tune=0;
    studio.bpm=study_limit(studio.bpm+tempo,40,140);
    if (tempo && !(set || tune || raga || redo) && (m==GAP || m==GURU || (m==COMPARE && studio.tune))) {   /* the same question, at another pace */
        cm_drill(studio.id,m,studio.set,studio.row,studio.bpm,studio.offset);
        return;
    }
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
    } else if (m==DAILY && cm_school_line()<5*daily_minutes(studio.set)) studio.last_tap=0;   /* (begun: the line before a restart is not its end) */
    else if (m==DAILY && !studio.result && !studio.last_tap) coach_award();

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
