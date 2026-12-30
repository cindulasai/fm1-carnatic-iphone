/* SPDX-License-Identifier: GPL-3.0-only */
/* MY MUSIC, in the SEQ list under MORE (studio.page 7): the ragas, players, feelings, parts, talas and lessons of the player's
 * own hours, and a raga to hear next. Counted by the minute, by what sounds as it ends. */
static const char *const show_name[SHOWS]={"AUTO","ONE PART","CONCERT","CONCERT RTP","RTP RAGAMALIKA","MY SONGS","TANPURA","TALAM"};
enum { P_VARNAM=5, P_NIRAVAL, P_TANI, PARTS };
static const char *const music_part[PARTS]={"ALAPANA","TANAM","KRITI","SWARAM","PALLAVI","VARNAM","NIRAVAL","TANI AVARTANAM"};
enum { MU_ALL, MU_RAGAS, MU_PLAYERS, MU_FEELS, MU_PARTS, MU_TALAS, MU_SHOWS, MU_LESSONS, MU_JOURNEY, MU_PAGES };
static const char *const music_title[MU_PAGES]={"MY MUSIC","MY RAGAS","MY PLAYERS","MY FEELINGS","PARTS I HEAR","MY TALAS","HOW I LISTEN","MY PRACTICE","MY RAGA MAP"};

static void stat_minute(int keys)
{
    if (studio.page || study.active) {
        int m=studio.page?studio.mode:LESSON_BOOK;
        if (studio.page && (studio.page!=2 || m==PROGRESS)) return;
        stat_add(S_LESSON+m);
    } else if (layers) {
        if (layers&PR_PAUSE) return;
        if (layers&1) stat_add(S_SHOW+SHOW_DRONE);
        if (layers&2) stat_add(S_SHOW+SHOW_TALAM);
    } else {
        cm_status_t st;
        cm_status(&st);
        int v=voice_order[voice_pos(cm_get(CP_VOICE))], stage=cm_get(CP_STAGE), tani=st.solo && st.solo<8, close=st.closing==2;
        if (!ui.playing) return;
        stat_add(S_RAGA+st.raga);
        if (!tani) stat_add(S_VOICE+v);
        if (st.aksharas) stat_add(S_TALA+st.tala);        /* (an alapana has none) */
        stat_add(S_SHOW+(tape.on?SHOW_SONG:stage==ST_AUTO?SHOW_AUTO:stage==ST_CONCERT?SHOW_CONCERT:stage==ST_CONCERT_RTP?SHOW_RTP:
                         stage==ST_CONCERT_RGM?SHOW_RGM:SHOW_PART));
        int part=tani?P_TANI:st.solo==8?P_NIRAVAL:st.solo==10?ST_SWARAM-1:st.item && st.form==1?P_VARNAM:st.stage-1;
        if (!close && part>=0 && part<PARTS) stat_add(S_PART+part);
    }
    stat_add(S_MISC+M_TOTAL);
    if (keys) stat_add(S_MISC+M_KEYS);
}

static void stats_keep(uint32_t now)       /* every frame */
{
    static uint32_t last, ms, touched, wait, ends;
    static uint8_t keys;
    uint32_t d=now-last;
    last=now;
    if (d>200u) d=0;                       /* (the first frame, or a flash being written) */
    if (ui.btn_prev || ui.keys_prev) touched=now;
    int lesson=studio.page==2 || study.active, on=lesson?now-touched<600000u:layers?!(layers&PR_PAUSE):ui.playing && !studio.page;
    if (on) {
        if (ui.keys_prev) keys=1;
        if ((ms+=d)>=60000u) ms=0, stat_minute(keys), keys=0;
    }
    cm_status_t st;
    cm_status(&st);
    if (st.ends>ends && !tape.on) stat_add(S_MISC+M_ENDS);
    ends=st.ends;
    if (!stat_dirty || (int32_t)(now-wait)<0) return;
    /* To the flash, a note a frame: at once in the first ten minutes and in a silence, then by fives. */
    int quiet=!on && !tape.on, many=now<600000u || quiet?1:5, i=0;
    while (i<STAT_N && stat_new[i]<many) i++;
    if (i==STAT_N) { if (many==1) stat_dirty=0; return; }
    uint32_t used=100;
    int k=stat_new[i]>8?8:stat_new[i];
    plat_store_noted(OBJ_SCENE2,&used,0);
    if (used<75u && !plat_store_note(OBJ_SCENE2,STAT_NOTE+8u*(uint32_t)i+(uint32_t)k-1u)) stat_new[i]=(uint8_t)(stat_new[i]-k), stat_noted++;
    else {                                 /* nearly full: the rest is for the raga's notes. It waits for a silence, then all is written afresh */
        wait=now+20000u;
        if (quiet && !studio.page) stat_noted=stat_box.taken+1, practice_store();
    }
}

/* ------------------------------------------------------------------ the pages --- */
static int music_top(int base,int n,int *best,int k)   /* the k most, the most first; how many there are */
{
    int m=0;
    for (int i=0;i<n;i++) {
        int v=stat_box.n[base+i], j;
        if (!v) continue;
        for (j=m<k?m++:k;j>0 && stat_box.n[base+best[j-1]]<v;j--) if (j<k) best[j]=best[j-1];
        if (j<k) best[j]=i;
    }
    return m;
}
static uint32_t music_feel(int f)          /* minutes in the ragas of that feeling */
{
    uint32_t t=0;
    for (int i=0;i<RAGA_N;i++) if (stat_box.n[i] && comp_feels(f,i)) t+=stat_box.n[i];
    return t;
}
static int music_mood(void)                /* the feeling heard most, 0: nothing yet */
{
    int best=0;
    uint32_t most=0;
    for (int f=FEEL_JOY;f<FEEL_N;f++) { uint32_t t=music_feel(f); if (t>most) most=t, best=f; }
    return best;
}
static int music_heard(void)
{
    int n=0;
    for (int i=0;i<RAGA_N;i++) n+=stat_box.n[i]!=0;
    return n;
}
static int music_next(void)                /* a raga not heard yet, of the favourite feeling if there is one; all heard: the least */
{
    int f=music_mood(), from=music_heard()*37%RAGA_N, least=-1;
    for (int any=!f;any<2;any++)
        for (int i=0;i<RAGA_N;i++) {
            int id=catalog[(from+i)%RAGA_N];
            if (!stat_box.n[id] && (any || comp_feels(f,id))) return id;
            if (least<0 || stat_box.n[id]<stat_box.n[least]) least=id;
        }
    return least;
}
static char *music_put(char *s,const char *t) { while (*t) *s++=*t++; *s=0; return s; }
static char *music_num(char *s,uint32_t n) { pr_number(s,(int)(n>999?999:n)); while (*s) s++; return s; }
static char *music_time(char *s,uint32_t min)          /* "12 MIN", "3 H 05" */
{
    if (min>=60) {
        s=music_put(music_num(s,min/60),min<6000?" H ":" H");
        if (min<6000) *s++=(char)('0'+min%60/10), *s++=(char)('0'+min%10), *s=0;
        return s;
    }
    return music_put(music_num(s,min)," MIN");
}
static void music_name(int page,int i,char *s)         /* up to 40 */
{
    char v[24];
    switch (page) {
    case MU_RAGAS: raga_digits(i,v); s=music_put(music_put(s,v),"  "); music_put(s,raga_get(i)->name); break;
    case MU_PLAYERS: cm_param_text(CP_VOICE,i,v,sizeof v); music_put(s,v); break;
    case MU_FEELS: music_put(s,FEELS[i]); break;
    case MU_PARTS: music_put(s,music_part[i]); break;
    case MU_TALAS: music_put(s,tala_get(i)->name); break;
    case MU_SHOWS: music_put(s,show_name[i]); break;
    default: music_put(s,i==LESSON_BOOK?courses[LESSONS]:courses[i]);
    }
}
static const struct { uint16_t base,n; } music_of[MU_PAGES]={[MU_RAGAS]={S_RAGA,RAGA_N},[MU_PLAYERS]={S_VOICE,VX_NLEAD},[MU_PARTS]={S_PART,PARTS},
    [MU_TALAS]={S_TALA,TALA_ATA+1},[MU_SHOWS]={S_SHOW,SHOWS},[MU_LESSONS]={S_LESSON,LESSON_BOOK+1}};

static void music_play(void)               /* the raga proposed, on the stage */
{
    int id=music_next();
    to_stage();
    if (song_waits()) return;
    if (tape.on) song_stop();
    else if (ui.playing || ui.paused) { if (ui.paused) music_pause(0); cm_play(0); }
    ui.playing=ui.paused=0;
    ui.page=PAGE_MAIN;
    raga_go(id);
    cm_set(CP_STAGE,play_stage);
    cm_seed(plat_ms());
    cm_play(1);
    ui.playing=1;
    ui_say("NEW FOR YOU",raga_get(id)->name);
    ann_say("PLAYING ",raga_get(id)->name,ANN_NOW);
}
static void music_input(uint32_t down,int d)
{
    if (down&(1u<<B_PLAY)) {
        if (studio.row==MU_JOURNEY) { music_play(); return; }
        d=1;
    }
    studio.row=(studio.row+MU_PAGES+d%MU_PAGES)%MU_PAGES;
    if (d || !down) ann_later(music_title[studio.row],ANN_NOW,100u,plat_ms());
}

static void music_row(int y,const char *name,uint32_t v,uint32_t most)
{
    char t[16];
    music_time(t,v);
    int w=text_w(&FONT_B,t);
    ui_text(234-w,y+3,&FONT_B,t,gold,0);
    ui_fit(6,y,22,220-w,name,white,0);
    cv_rect(6,y+23,228,4,plum);
    cv_rect(6,y+23,most?(uint32_t)(1+227u*v/most):1u,4,gold);
}
static void music_draw(void)
{
    int page=studio.row, best[5], n=0, total=stat_box.n[S_MISC+M_TOTAL];
    char t[64]="", v[48], *s=t;
    cv_begin(240,194,ink);
    cv_rect(0,0,240,30,plum);
    ui_text(120,3,&FONT_M,music_title[page],white,1);
    if (page==MU_JOURNEY) {
        int next=music_next(), f=music_mood(), hit=music_top(S_RAGA,RAGA_N,best,1), heard=music_heard();
        for (int i=0;i<RAGA_N;i++) {       /* a square each, in the order of PRESETS */
            int id=catalog[i];
            cv_rect(7+12*(i%19),60+12*(i/19),10,10,id==next?mint:hit && id==best[0]?white:stat_box.n[id]?gold:plum);
        }
        music_put(music_num(s,(uint32_t)heard)," OF 151 RAGAS HEARD");
        ui_fit(120,34,22,236,t,white,1);
        s=music_put(t,heard==RAGA_N?"HEARD LEAST":"NEW TO YOU");
        if (f && comp_feels(f,next)) music_put(music_put(s,": "),FEELS[f]);
        ui_text(120,157,&FONT_XS,t,mint,1);
        music_name(MU_RAGAS,next,v);
        ui_fit(120,171,22,236,v,white,1);
        music_put(t,"GOLD: HEARD   WHITE: MOST   GREEN: NEXT");
    } else if (!total) {
        ui_text(120,70,&FONT_C,"Nothing here yet.",white,1);
        ui_text(120,100,&FONT_C,"Play for a minute,",white,1);
        ui_text(120,122,&FONT_C,"then come and see!",white,1);
    } else if (page==MU_ALL) {
        static const char *const what[4]={"RAGA","PLAYER","TALA","FEELING"};
        static const uint8_t of[4]={MU_RAGAS,MU_PLAYERS,MU_TALAS,MU_FEELS};
        music_put(music_time(t,(uint32_t)total)," SO FAR");
        ui_text(120,34,&FONT_M,t,gold,1);
        for (int i=0;i<4;i++) {
            int y=66+32*i, mood=music_mood(), any=i==3?mood:music_top(music_of[of[i]].base,music_of[of[i]].n,best,1);
            cv_rect(4,y,232,29,plum);
            ui_text(10,y+8,&FONT_XS,what[i],gold,0);
            if (any) music_name(of[i],i==3?mood:best[0],v);
            else music_put(v,"-");
            ui_fit(148,y+3,22,168,v,white,1);
        }
        music_put(t,"WHAT YOU HEAR THE MOST");
    } else {
        uint32_t most=0, sum=0;
        if (page==MU_FEELS) {              /* a raga may have more than one */
            uint32_t m[FEEL_N];
            for (int f=1;f<FEEL_N;f++) { m[f]=music_feel(f); if (m[f]>most) most=m[f]; }
            for (int f=1;f<FEEL_N;f++) {
                music_time(v,m[f]);
                int w=text_w(&FONT_B,v), y=34+26*(f-1);
                ui_text(234-w,y+2,&FONT_B,v,gold,0);
                ui_fit(6,y,20,220-w,FEELS[f],white,0);
                cv_rect(6,y+20,228,3,plum);
                if (most && m[f]) cv_rect(6,y+20,1+227u*m[f]/most,3,gold);
            }
            int mood=music_mood();
            if (mood) music_put(music_put(music_put(s,"YOU LOVE "),FEELS[mood])," RAGAS");
            n=1;
        } else {
            int base=music_of[page].base;
            n=music_top(base,music_of[page].n,best,5);
            for (int i=0;i<music_of[page].n;i++) sum+=stat_box.n[base+i];
            for (int i=0;i<n;i++) {
                music_name(page,best[i],v);
                music_row(34+32*i,v,stat_box.n[base+best[i]],stat_box.n[base+best[0]]);
            }
            if (page==MU_SHOWS && stat_box.n[S_MISC+M_ENDS])
                music_put(music_num(music_put(s,"CONCERTS TO THE END: "),stat_box.n[S_MISC+M_ENDS]),"");
            else if (page==MU_LESSONS && stat_box.n[S_MISC+M_KEYS]) {
                music_time(v,stat_box.n[S_MISC+M_KEYS]);
                music_put(music_put(s,"YOU PLAYED THE KEYS: "),v);
            } else if (sum) {
                music_name(page,best[0],v);
                char *share=music_put(music_put(s,page==MU_RAGAS?raga_get(best[0])->name:v),": ");
                music_put(music_num(share,(100u*stat_box.n[base+best[0]]+sum/2)/sum)," % OF YOUR TIME");
                if (text_w(&FONT_XS,t)>236) memmove(t,share,sizeof t-(unsigned)(share-t));     /* (a long name: it is the first above) */
            }
        }
        if (!n) {
            ui_text(120,85,&FONT_C,page==MU_LESSONS?"No lessons yet.":"Nothing here yet.",white,1);
            if (page==MU_LESSONS) ui_text(120,110,&FONT_C,"They are here in SEQ.",white,1);
        }
    }
    cv_blit(0,0);
    cv_begin(240,46,ink);
    ui_fit(120,2,18,236,t,white,1);
    ui_text(120,24,&FONT_XS,page==MU_JOURNEY?"PLAY HEARS IT    SELECT PAGE    SEQ BACK":"SELECT NEXT PAGE     SEQ BACK",gold,1);
    for (int i=0;i<MU_PAGES;i++) cv_rect(120-6*MU_PAGES+12*i+3,41,6,3,i==page?gold:plum);
    cv_blit(0,194);
}
