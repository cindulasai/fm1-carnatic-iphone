/* SPDX-License-Identifier: GPL-3.0-only */
/* RESET, in the SEQ list before ABOUT (studio.page 4). This raga: its anchor and the player's notes, its settings the
 * factory's. All ragas: every anchor and the usual settings; practice stays. Scores: the lessons' scores and flowers, to practise again. My music: its counts. Factory: everything saved, as when new (the
 * panel's calibration belongs to the unit and stays). PLAY asks first, for the factory twice. */
static void factory_practice(void)
{
    const struct record blank = {.magic=0x31555453,.bpm=60,.course=255};
    for (int i=0;i<PR_COUNT;i++) pr_set(i,pr_default(i));
    record=blank;
    memset(&places,0,sizeof places);
    studio.page=0;                         /* (nothing of this visit is a place) */
    studio.mode=LESSONS;
    studio_return=study.active=singer_index=0;
    study.mode=study.ex=study.line=study.speed=study.current=study.part=0;
    study.flow=1;
    study.bpm=60;
}

static int reset_do(int what)              /* 0: done */
{
    if (tape.on) { song_stop(); ui.page=PAGE_MAIN; }      /* (or its end would bring the old settings back) */
    int id=cm_get(CP_RAGA), rc;
    anchor_t f;
    if (what==RESET_SCORES) { scores_clear(); return record_store(); }
    if (what==RESET_MUSIC || what==RESET_FACTORY) stat_clear(), stat_noted=stat_box.taken+1;     /* (the notes go too) */
    if (what==RESET_MUSIC) return practice_store();
    anchor_factory(&f);
    if (what==RESET_FACTORY) {
        cm_panic();
        ui.playing=ui.paused=0;
        tape.rec=REC_NO, tape.row=0;
        id=first_raga();
        cm_set(CP_RAGA,id);
        cm_set(CP_STAGE,play_stage=cm_param(CP_STAGE)->def);
        singer_use(2), singer_use(0);
        fx_part=PART_LEAD;
        rgm_on=1;
        cm_feel(FEEL_ANY);
        cm_band(BAND_RAGA);
        factory_practice();
    }
    if (what) {
        memset(a_box,0,sizeof a_box);
        memset(&a_last,0,sizeof a_last);
        cm_tone_load(0,0);
        cm_tone_save(&a_last.tones);
        a_last.usual=f;
        a_own=0;
    } else {
        if (!a_own) {                      /* (the other ragas keep the usual settings) */
            anchor_take(&a_last.usual,-1);
            cm_tone_save(&a_last.tones);
        }
        memset(anchor(id),0,sizeof f);
        cm_fx_set(f.voice_tala&31,0);
        a_own=1;
    }
    anchor_give(&f);
    cm_line_set(-1,0,0,0);
    rc=anchor_store(what?-1:id) || settings_store();
    if (what==RESET_FACTORY) {
        rc|=practice_store() || record_store()!=0 || plat_songs_clear()!=0;
        studio_init();
        forget_views();
        studio.page=4;                     /* (the page stays, to say it is done) */
        studio.mode=RESET;
        studio.row=RESET_FACTORY;
    }
    return rc;
}

static const char *const reset_name[RESETS]={"THIS RAGA","ALL RAGAS","SCORES + FLOWERS","MY MUSIC","FACTORY SETTINGS"};
static void reset_input(uint32_t down,int d)
{
    if (d) {
        studio.row=study_limit(studio.row+d,0,RESETS-1);
        studio.set=studio.saved=0;
        ann_say(reset_name[studio.row],0,ANN_NOW);
    } else if (down&(1u<<B_PLAY)) {
        studio.saved=0;
        if (studio.set<(studio.row==RESET_FACTORY?2:1)) {
            ++studio.set;
            ann_say(studio.set==2?"LAST WARNING":"ARE YOU SURE",0,ANN_NOW);
        } else {
            studio.set=0;
            studio.saved=reset_do(studio.row)?-1:1;
            ann_say(studio.saved>0?"RESET DONE":"FLASH ERROR",0,ANN_NOW);
        }
    } else if (down) studio.set=studio.saved=0;
}

static void reset_draw(void)
{
    static const char *const what[RESETS][2]={{"Its settings, sound and your notes","go back to the original."},
        {"Every raga's settings, sound, notes.","Practice and scores stay."},
        {"Lesson scores and flowers go to 0.","Bookmarks, ragas and sounds stay."},
        {"What you heard and practised","is counted from 0 again."},
        {"Everything saved is erased: songs,","ragas, practice, scores, flowers."}};
    int p=studio.row, asked=studio.set;
    place(0,0,8,0,0);
    cv_begin(240,120,ink);
    ui_text(120,2,&FONT_C,"RESET",gold,1);
    for (int i=0;i<RESETS;i++) {
        cv_rect(8,25+19*i,224,18,i==p?ivory:plum);
        ui_text(120,26+19*i,&FONT_B,i?reset_name[i]:raga_get(cm_get(CP_RAGA))->name,i==p?ink:white,1);
    }
    cv_blit(0,0);
    cv_begin(240,120,ink);
    if (asked) {
        cv_rect(8,4,224,76,rose);
        ui_text(120,10,&FONT_B,asked==2?"LAST WARNING":"ARE YOU SURE?",RGB(255,255,255),1);
        guide_line(33,asked==2?"This cannot be undone.":what[p][0],RGB(255,255,255));
        guide_line(53,asked==2?"The unit will be as when new.":what[p][1],RGB(255,255,255));
    } else if (studio.saved) {
        ui_text(120,20,&FONT_B,studio.saved>0?"DONE":"FLASH ERROR",mint,1);
        guide_line(45,studio.saved<0?"Not everything was kept.":p==RESET_FACTORY?"As when new.":p==RESET_SCORES?"Practise again from the start.":p==RESET_MUSIC?"The next minute is the first.":p?"All ragas are as when new.":"This raga is as when new.",white);
    } else {
        guide_line(14,what[p][0],white);
        guide_line(34,what[p][1],white);
    }
    ui_text(120,102,&FONT_XS,asked?"PLAY YES     SELECT NO":"SELECT CHOOSE    PLAY RESET    SEQ BACK",cream,1);
    cv_blit(0,120);
}
