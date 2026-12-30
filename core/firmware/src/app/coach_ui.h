/* SPDX-License-Identifier: GPL-3.0-only */
/* The octave from the C key: white keys the raga's swaras in order (keymap.h), the first that is this one in gold. */
static int echo_key(const raga_t *g,int l)
{
    static const int white[]={0,2,4,5,7,9,11};
    for (int j=0;j<7;j++) if (raga_note(g,key_swara(7+white[j],0,g))==raga_note(g,l)) return j;
    return -1;
}
static void echo_hint(const raga_t *g,int l)
{
    int key=echo_key(g,l);
    for (int j=0;j<7;j++)
        cv_rect(64+16*j,47,15,17,j==key?gold:ivory);
    for (int j=1;j<7;j++) if (j!=3)
        cv_rect(59+16*j,47,9,11,ink);
}
/* A cycle in another tala: five beats a line (half of a laghu of seven), a bar at the end of each anga; two small letters share a
 * place where they are sung twice as fast. */
static void verse_cells(const piece_t *p,const verse_t *v,const raga_t *g,int pos,int reply)
{
    const tala_t *t=tala_get(p->tala);
    int per=t->anga[0]==7?14:20,w=230/per,cells=4*t->aksharas,lines=(cells+per-1)/per,h=lines>2?15:23,anga=0,end=4*t->anga[0],k=0;
    verse_line_t line;
    verse_line(v->score,&line);
    for (int j=0;j<cells;j++) {
        int x=4+j%per*w,y=j/per*h;
        if (j==pos) cv_rect(x,y,w,h,reply?mint:gold);
        if (k>=line.n || line.at[k]>=2*j+2) ui_text(x+w/2,y+1,&FONT_XS,",",ink,1);
        for (;k<line.n && line.at[k]<2*j+2;k++) {
            char label[]={raga_swara_name(g,line.l[k])[0],0};
            int two=line.at[k+1]-line.at[k]==1 || line.at[k]%2, u=x+(two?w/4+line.at[k]%2*((w+1)/2):w/2);
            ui_text(u,y+1,&FONT_XS,label,ink,1);
            if (line.l[k]<0 || line.l[k]>=g->n) cv_rect(u-1,y+(line.l[k]<0?h-2:0),3,2,ink);
        }
        if (j+1==end) {
            cv_rect(x+w,y+1,1,h-2,bronze);
            if (j+1==cells) cv_rect(x+w+2,y+1,1,h-2,bronze);
            else end+=4*t->anga[++anga];
        }
    }
}
static void verse_draw(void)
{
    const piece_t *p=&pieces[studio.set];
    const raga_t *g=raga_get(p->id);
    int row=study_limit(cm_school_line(),0,p->n-1);
    const verse_t *v=&p->rows[row];
    int div=verse_div(p,v),beats=verse_beats(p),length=beats*div,step=cm_lesson_step()/(verse_quick(v)?2:1);
    int pos=step%length,beat=pos/div,reply=step>=length,half=length/2,adi=p->tala==TALA_ADI;
    char b[16];
    cv_begin(240,157,ink);
    classroom(reply,gesture_beat(p->tala,1,beat),cm_school_phase(),0,beat+1);
    cv_rect(0,0,240,24,plum);
    title_number(p->id,24);
    ui_text(120,1,&FONT_C,courses[studio.mode],white,1);
    ui_text(213,4,&FONT_XS,studio.offset?"2X":"1X",gold,1);
    on_mat(120,105,tala_get(p->tala)->name,white);
    on_mat(120,123,v->section,gold);
    cv_rect(0,140,240,17,ink);
    two_names(140,p->name,g->name);
    cv_blit(0,0);
    cv_begin(240,83,ink);
    cv_rect(0,0,240,46,ivory);
    if (!adi) verse_cells(p,v,g,pos,reply);
    for (int j=0;adi && j<length;j++) {
        int w=220/half,x=4+(j%half)*230/half,y=(j/half)*23;
        int held=v->score[j]==',',l=held?0:verse_note(v->score[j]);
        char label[]={held?',':raga_swara_name(g,l)[0],0};
        if (j==pos) cv_rect(x,y,w,23,reply?mint:gold);
        ui_text(x+w/2,y+2,&FONT_B,label,ink,1);
        if (l<0 || l>=g->n) cv_rect(x+w/2-1,y+(l<0?20:1),3,2,ink);
        if ((j+1)%half==0 || j+1==6*div) cv_rect(x+w,y+2,1,19,bronze);
        if (j+1==length) cv_rect(x+w+2,y+2,1,19,bronze);
    }
    ui_text(25,48,&FONT_XS,"LINE",gold,1);
    ui_text(46,48,&FONT_XS,pr_number(b,row+1),white,1);
    ui_text(60,48,&FONT_XS,"/",white,1);
    ui_text(74,48,&FONT_XS,pr_number(b,p->n),white,1);
    ui_text(128,48,&FONT_XS,studio.flow?"K3 AUTO":"K3 LOOP",mint,1);
    ui_text(189,48,&FONT_XS,"K1 BPM",gold,1);
    ui_text(222,48,&FONT_XS,pr_number(b,studio.bpm),white,1);
    ui_text(120,66,&FONT_XS,"ALGO SECTION   SELECT LINE   K2 SPEED",white,1);
    cv_blit(0,157);
}

static char *scat(char *d,const char *s)
{
    while (*s) *d++=*s++;
    *d=0;
    return d;
}
/* Swara names of a bit set over a raga's notes, space separated. */
static void note_list(char *out,const raga_t *g,int bits)
{
    char *p=scat(out,"");
    for (int i=0;i<g->n;i++) if (bits>>i&1) p=scat(scat(p,raga_swara_name(g,i))," ");
}
static void lakshana_draw(const raga_t *g)
{
    char a[48],b[24];
    int pg=studio.row;
    if (pg==0) {
        ui_text(4,28,&FONT_XS,"ARO",gold,0);
        ui_text(30,28,&FONT_XS,g->aro,white,0);
        ui_text(4,42,&FONT_XS,"AVA",gold,0);
        ui_text(30,42,&FONT_XS,g->ava,white,0);
        ui_text(120,54,&FONT_XS,g->kind,cream,1);
    } else if (pg==1) {
        note_list(a,g,g->jiva);
        ui_text(4,28,&FONT_XS,"JIVA",gold,0);
        ui_text(48,28,&FONT_XS,a,white,0);
        note_list(a,g,g->nyasa);
        ui_text(4,42,&FONT_XS,"NYASA",gold,0);
        ui_text(48,42,&FONT_XS,a,white,0);
        ui_text(120,54,&FONT_XS,"DWELL ON JIVA   REST ON NYASA",cream,1);
    } else if (pg==2) {
        for (int i=0;i<g->n;i++) {
            scat(scat(scat(a,raga_swara_name(g,i))," "),gamaka_word[g->gamaka[i]]);
            ui_text(8+118*(i%2),24+10*(i/2),&FONT_XS,a,g->gamaka[i]?mint:white,0);
        }
    } else {
        ui_text(4,28,&FONT_XS,"PHRASE",gold,0);
        ui_text(50,28,&FONT_XS,pr_number(b,studio.set+1),mint,0);
        ui_text(4,42,&FONT_XS,g->prayoga[studio.set],white,0);
        ui_text(4,54,&FONT_XS,guide[studio.id].mood,cream,0);
    }
}
static void compare_draw(int r)
{
    char a[24];
    int cut=120;                           /* where B begins: a long name takes room from the other */
    for (int j=0;j<2;j++) {
        int need=text_w(&FONT_XS,raga_get(compare_pairs[studio.set][j])->name)+text_w(&FONT_XS,"A ")+8;
        if (need>119) cut=j?240-need:need;
    }
    for (int j=0;j<2;j++) {
        const raga_t *g=raga_get(compare_pairs[studio.set][j]);
        int right=studio.tune && r && j==studio.target,pick=studio.tune?j==studio.guess:j==(studio.row&1);
        cv_rect(j?cut+1:1,26,j?238-cut:cut-2,15,right?mint:pick?gold:plum);
        scat(scat(a,j?"B ":"A "),g->name);
        ui_text(j?cut+4:4,27,&FONT_XS,a,right || pick?ink:white,0);
    }
    const raga_t *x=raga_get(compare_pairs[studio.set][0]),*y=raga_get(compare_pairs[studio.set][1]);
    if (studio.tune) {
        ui_text(120,43,&FONT_XS,r?(r>0?"CORRECT   PLAY NEXT":"ANSWER IN GREEN   PLAY NEXT"):"WHICH WAS PLAYING?  SELECT, PLAY",gold,1);
        return;
    }
    char one[40],two[40];
    mask_names(one,raga_mask(x),raga_mask(y));
    mask_names(two,raga_mask(y),raga_mask(x));
    if (*one || *two) {
        ui_text(4,43,&FONT_XS,"A ONLY",gold,0);
        ui_text(52,43,&FONT_XS,*one?one:"-",white,0);
        ui_text(4,54,&FONT_XS,"B ONLY",gold,0);
        ui_text(52,54,&FONT_XS,*two?two:"-",white,0);
    } else {
        /* The same swaras: only the lines differ. */
        ui_text(4,43,&FONT_XS,"A ARO",gold,0);
        ui_text(46,43,&FONT_XS,x->aro,white,0);
        ui_text(4,54,&FONT_XS,"B ARO",gold,0);
        ui_text(46,54,&FONT_XS,y->aro,white,0);
    }
}
static void korvai_draw(const drill_t *d,int step,int phase)
{
    char b[16],a[32];
    korvai_t k=korvai_make(studio.row,studio.set);
    int half=2*k.N,i=step%half,reply=step>=half,r=studio.result;
    int w=232/(half+1);
    for (int j=0;j<=half;j++) {
        int at=j==half?4:korvai_at(&k,j-(half-k.K));
        int x=4+j*w;
        cv_rect(x,at?1:12,w>1?w-1:1,at?18:6,j==i?(reply?mint:gold):at?(reply?pine:bronze):plum);
        if (j%k.g==0 && j<half) cv_rect(x,21,1,2,silk);
    }
    ui_text(4,24,&FONT_XS,eduppu_name[studio.set],gold,0);
    ui_text(120,24,&FONT_XS,scat(scat(a,pr_number(b,k.K))," PULSES")?a:a,cream,1);
    ui_text(183,24,&FONT_XS,pr_number(b,studio.hits),mint,1);
    ui_text(201,24,&FONT_XS,"/",white,1);
    ui_text(220,24,&FONT_XS,pr_number(b,studio.taps),white,1);
    scat(scat(scat(scat(a,"PHRASE "),pr_number(b,k.P))," GAP "),pr_number(b,k.G));
    char *e=a;
    while (*e) ++e;
    if (k.R) scat(scat(e," RUN-IN "),pr_number(b,k.R));
    ui_text(120,38,&FONT_XS,a,white,1);
    ui_text(120,52,&FONT_XS,!reply?"LISTEN, THEN TAP IT BACK":r>0?"ON THE PULSE":r==-1?"EARLY":r==-2?"LATE":r==-3?"NO STROKE HERE":"TAP THE SAME STROKES",
            r>0?mint:white,1);
    (void)phase;
}

static void coach_draw(void)
{
    if (studio.mode==SWARAJATI || studio.mode==VARNAM) { verse_draw(); return; }
    static const char *const daily[]={"SHRUTI","SARALI","JANTA","TALA","DATU"};
    int m=studio.mode,s=studio.set,r=studio.result;
    const raga_t *g=raga_get(studio.id);
    int gap=m==GAP || m==GURU, curve=m==CURVE || m==ORNAMENT, kv=m==KORVAI;
    int block=m==DAILY?study_limit(cm_school_line(),0,5*daily_minutes(s)-1):0;
    int section=m==DAILY?block/daily_minutes(s):0;
    drill_t d=m==DAILY?daily_line(g,block,s):drill_make(g,m,s,studio.row);
    int step=cm_lesson_step(),phase=cm_school_phase(),i=step%d.n;
    int reply=step>=d.n, silent=m==RHYTHM && step>=2*d.n;
    int beat=m==RHYTHM || m==DAILY || kv;
    int turn=m==RHYTHM?silent:gap || (curve && studio.row!=1)?0:reply;
    int akshara=kv?step%d.n/korvai_make(studio.row,s).g%(d.n/2/korvai_make(studio.row,s).g):i;
    int done=m==DAILY && !studio.last_tap && cm_school_line()>=5*daily_minutes(s);
    int secret=m==COMPARE && studio.tune && !r;       /* (the quiz: nothing names what sounds) */
    char b[16],voice[24];
    cv_begin(240,157,ink);
    classroom(done?-1:turn,beat?gesture_beat(d.meter,kv?1:d.jati,akshara):0,phase,beat && m!=DAILY?0:d.notes[i],beat?akshara+1:0);
    cv_rect(0,0,240,24,plum);
    ui_text(120,1,&FONT_C,courses[m],white,1);
    if (m!=RHYTHM && !kv && !secret) title_number(studio.id,24);
    ui_text(213,4,&FONT_XS,pr_number(b,m==GURU?studio.level+1:s+1),gold,1);
    if (m==GURU && studio.fresh==2) ui_text(213,13,&FONT_XS,"REVISIT",white,1);
    if (curve) {
        cv_rect(70,102,100,18,ink);
        ui_text(120,103,&FONT_XS,studio.row==1?"SING BACK":studio.row?"LOOP":"COMPARE",gold,1);
        cv_rect(74,124,92,14,ink);
        ui_text(108,124,&FONT_XS,"K2 DEPTH",white,1);
        ui_text(149,124,&FONT_XS,pr_number(b,studio.offset),mint,1);
    } else if (m!=RHYTHM && !kv) {
        voice_label(voice,sizeof voice,0);
        on_mat(120,123,voice,white);
    }
    if ((r>0 && m!=RHYTHM) || done) {
        for (int j=0;j<5;j++) flower(94+j*13,103+(j-2)*(j-2),gold);
    }
    cv_rect(0,140,240,17,ink);
    ui_text(120,140,&FONT_B,m==RHYTHM?pr_cycle(d.meter,d.jati,i).name:kv?tala_get(d.meter)->name:
            m==ORNAMENT?ornament_name[s]:m==MANODHARMA?manodharma_stage[s]:secret?"A OR B?":g->name,white,1);
    cv_blit(0,0);
    cv_begin(240,83,ink);
    const char *hint="PRESETS RAGA   ALGO PHRASE   K4 TONE";
    if (m==RHYTHM) {
        int w=232/d.n;
        for (int j=0;j<d.n;j++) {
            int x=120+(2*j+1-d.n)*w/2;
            cv_rect(x-w/2,1,w-2,18,i==j?gold:pr_cycle(d.meter,d.jati,j).start?pine:plum);
            if (d.n<=16 || pr_cycle(d.meter,d.jati,j).start) ui_text(x,3,&FONT_XS,pr_number(b,j+1),j==i?ink:white,1);
        }
        static const char *const jati[]={"TISRA","CHATUSRA","KHANDA","MISRA","SANKIRNA"};
        ui_text(44,23,&FONT_XS,silent?"SILENT":"TAP A KEY",gold,1);
        if (s>=TALA_N) ui_text(120,34,&FONT_XS,jati[d.jati],cream,1);
        ui_text(120,23,&FONT_XS,!r?"FOLLOW":r>0?"ON BEAT":r==-1?"EARLY":"LATE",r>0?mint:white,1);
        ui_text(183,23,&FONT_XS,pr_number(b,studio.hits),mint,1);
        ui_text(201,23,&FONT_XS,"/",white,1);
        ui_text(220,23,&FONT_XS,pr_number(b,studio.taps),white,1);
        ui_text(40,45,&FONT_XS,"K1 BPM",gold,1);
        ui_text(78,45,&FONT_XS,pr_number(b,studio.bpm),white,1);
        ui_text(146,45,&FONT_XS,"K2 SPEED",gold,1);
        ui_text(193,45,&FONT_XS,studio.row==0?"1X":studio.row==1?"2X":"4X",white,1);
        hint="ALGO TALA   PLAY RESET   SEQ BACK";
    } else if (kv) {
        korvai_draw(&d,step,phase);
        hint=korvai_only(studio.row,s)?"ALGO EDUPPU  ONLY ONE FITS  PRESETS":"ALGO EDUPPU  SELECT NEXT  PRESETS TALA";
    } else {
        int w=232/d.n;
        cv_rect(0,0,240,25,ivory);
        for (int j=0;j<d.n;j++) {
            int x=120+(2*j+1-d.n)*w/2,l=d.notes[j];
            int hide=secret || (gap && !r && j==studio.offset);
            int cursor=m==ECHO && reply?studio.guess:i;
            if (m==ECHO && j<studio.guess) cv_rect(x-w/2,0,w,25,mint);
            if (j==cursor && !done) cv_rect(x-w/2,0,w,25,gold);
            char letter[]={raga_swara_name(g,l)[0],0};
            ui_text(x,3,w<23 || w>=30?&FONT_B:&FONT_XS,hide?"?":m==DAILY && section==3?"*":(d.holds>>j)&1?",":w<23?letter:raga_phrase_name(g,d.notes,d.n,j),ink,1);
            if (!hide && (l<0 || l>=g->n)) cv_rect(x-1,l<0?21:2,3,3,ink);
        }
        if (gap) {
            for (int j=0;j<3;j++) {
                int right=r && j==studio.target,selected=j==studio.guess;
                cv_rect(2+j*80,28,76,18,right?mint:selected?gold:plum);
                ui_text(40+80*j,29,&FONT_XS,j==studio.target?raga_phrase_name(g,d.notes,d.n,studio.offset):raga_swara_name(g,studio.choices[j]),right || selected?ink:white,1);
            }
            ui_text(120,48,&FONT_XS,r?(r>0?"ANSWER CORRECT   PLAY NEXT":"ANSWER IN GREEN   PLAY RETRY"):"SELECT SWARA   PLAY CHECK",gold,1);
        } else if (m==ECHO) {
            ui_text(120,27,&FONT_S,r>0?"WELL DONE":r<0?"TRY THAT NOTE AGAIN":reply?"SING IT, OR PLAY IT":"LISTEN",r>0?mint:gold,1);
            if (reply && r<=0)
                echo_hint(g,d.notes[studio.guess]);
            else ui_text(120,49,&FONT_XS,r>0?"PLAY FOR THE NEXT PHRASE":"THEN SING IT BACK, OR PLAY THE GOLD KEYS",white,1);
            hint=studio.flow?"PRESETS RAGA   ALGO PHRASE   K3 AUTO":"PRESETS RAGA   ALGO PHRASE   K3 LOOP";
        } else if (m==LAKSHANA) {
            lakshana_draw(g);
            hint="ALGO PHRASE  SELECT PAGE  PRESETS";
        } else if (m==COMPARE) {
            compare_draw(r);
            hint=studio.tune?"K3 LEFT LISTEN":"SELECT A OR B   K3 RIGHT QUIZ   ALGO PAIR";
        } else if (m==MANODHARMA) {
            ui_text(4,29,&FONT_XS,"STAGE",gold,0);
            ui_text(44,29,&FONT_XS,pr_number(b,s+1),mint,0);
            ui_text(54,29,&FONT_XS,"/ 4",white,0);
            ui_text(120,43,&FONT_XS,manodharma_ask[s],white,1);
            ui_text(172,29,&FONT_XS,"PHRASE",gold,0);
            ui_text(222,29,&FONT_XS,pr_number(b,studio.row+1),mint,0);
            hint="ALGO STAGE  SELECT NEXT  PRESETS RAGA";
        } else if (curve) {
            /* Trace the actual sounding contour, including the instrument's limits. */
            static int8_t trace[120];
            static int prev;
            int col=(i*100+phase)*120/(100*d.n);
            cm_status_t st;
            cm_status(&st);
            int y=study_limit(52-st.melody_cents/62,29,62);
            int rest=reply && studio.row==1;
            for (int j=0;j<d.n;j++) {
                int l=d.notes[j];
                int c=(int)(raga_phrase_variant(g,d.notes,d.n,j)?raga_anya_cents(g,l):raga_cents(g,l));
                cv_rect(240*j/d.n,study_limit(52-c/62,29,62),240/d.n-2,1,wood);
            }
            if (col<prev) prev=0;
            for (int j=prev;j<=col;j++) trace[j]=y;
            prev=col;
            for (int j=0;!rest && j<=col;j++) if (trace[j]>=27)
                cv_rect(2*j,trace[j],2,2,reply?mint:gold);
            ui_text(35,26,&FONT_XS,rest?"SING":reply || studio.row?"GAMAKA":"PLAIN",white,1);
            hint=cm_get(CP_VOICE)==VX_HARMONIUM?"FIXED PITCH   K4 TRY VIOLIN":m==ORNAMENT?ornament_note[s]:"K1 BPM   ALGO PHRASE   K3 MODE";
        } else {
            ui_text(53,30,&FONT_XS,done?"WELL DONE":daily[section],gold,1);
            ui_text(134,30,&FONT_XS,pr_number(b,daily_minutes(s)),white,1);
            ui_text(173,30,&FONT_XS,"MIN",white,1);
            for (int j=0;j<5;j++) cv_rect(6+46*j,51,43,5,done || section>j?mint:section==j?gold:plum);
            hint="ALGO MINUTES   PLAY RESTART";
        }
    }
    ui_text(120,66,&FONT_XS,studio.saved?(studio.saved>0?"SAVED":"FLASH ERROR"):tempo_shown(m==DAILY?80:studio.bpm,hint),white,1);
    cv_blit(0,157);
}
