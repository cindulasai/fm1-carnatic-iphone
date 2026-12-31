/* SPDX-License-Identifier: GPL-3.0-only */
/* HELP & SECRETS, the first entry of the SEQ list (studio.page 6): touch a button, a knob or a key and its page says what it
 * does, in words a child can read; SELECT turns the pages like a book, SEQ closes it. Nothing touched here acts. The lines are
 * set by hand (tests/scenarios/s66_help.cms: every page fits the screen, every control finds its own). */
enum { H_START, H_PLAY, H_GLO, H_EDIT, H_HOME, H_PRESET, H_ALGO, H_SELECT, H_K1, H_K2, H_K3, H_K4, H_SCL, H_FX, H_SEQ, H_ENV,
       H_LFO, H_REC, H_ARP, H_SAVE, H_OCT, H_WHITE, H_BLACK, HELP_PAGES };
static const struct { const char *name,*line[3],*secret[2]; } help_pages[]={
    [H_START]={"TOUCH ANYTHING",{"Press any button.","Turn any knob.","I tell you what it does!"},{"Turn SELECT to read","it all like a book."}},
    [H_PLAY]={"PLAY",{"Starts the music.","Press again: it waits.","Once more: it goes on."},{"Hold it for a","goodbye song."}},
    [H_GLO]={"GLO",{"A whole concert,","just for you!","Sit back and listen."},{"Hold it: happy, tender,","morning... you choose!"}},
    [H_EDIT]={"EDIT",{"The grand concert.","One little tune grows","and grows like a tree."},{"Hold it: many ragas in a","garland, or only one."}},
    [H_HOME]={"HOME",{"Back to the stage,","from anywhere.","The music stays as it is."},{"Lost? Press HOME.","Here, press it twice."}},
    [H_PRESET]={"PRESETS",{"Picks the raga.","A raga is a family of","notes with a feeling."},{"Hold SCL and turn it:","jump by letter, A B C."}},
    [H_ALGO]={"ALGORITHM",{"Picks the talam,","the beat that you clap.",0},{"The little squares on","the stage count it."}},
    [H_SELECT]={"SELECT",{"Picks what is played:","slow and dreamy, a song,","or quick, dancing notes."},{"AUTO plays them all,","one after another."}},
    [H_K1]={"KNOB 1",{"Slow like an elephant,","or fast like a deer!","This is KALAM, the speed."},{"40 is the slowest,","120 is the fastest."}},
    [H_K2]={"KNOB 2",{"Makes the notes swing","and slide.","This is GAMAKA."},{"Turn it to 0 and hear","how plain it gets!"}},
    [H_K3]={"KNOB 3",{"Moves all the music","higher or lower.","This is SRUTI."},{"Sing along! Turn it till","your voice feels happy."}},
    [H_K4]={"KNOB 4",{"Picks who leads: veena,","flute, violin, a singer,","even a fat analog synth."},{"A new player, a new","face: look at the stage!"}},
    [H_SCL]={"SCL",{"Shows the raga's notes.","Press again: its hour,","its feeling, its songs."},{"PRESETS still picks","another raga there."}},
    [H_FX]={"FX",{"Paint the sound: soft,","bright, near or far.","SELECT picks what."},{"Hold it: new players","come in at a concert!"}},
    [H_SEQ]={"SEQ",{"Your music school:","first lessons, songs","and games for the ear."},{"MY MUSIC, under MORE,","knows what you love!"}},
    [H_ENV]={"ENV",{"The tanpura: a soft hum","to sing with.","Press again: it stops."},{"ENV and LFO can","play together."}},
    [H_LFO]={"LFO",{"The talam: it keeps the","beat while you practise.","Press again: it stops."},{"ENV and LFO can","play together."}},
    [H_REC]={"REC",{"Records your music.","REC again: stop.","Then SAVE: keep it."},{"It starts right when","you press it!"}},
    [H_ARP]={"ARP",{"Your own songs live here.","SELECT picks one,","PLAY plays it."},{"Touch the keys and play","along with your song!"}},
    [H_SAVE]={"SAVE",{"Keeps this raga just","the way you like it.","After REC: keeps the song."},{"Every raga can have","its own way."}},
    [H_OCT]={"OCT -   OCT +",{"OCT - makes the keys low,","like a big drum.","OCT + makes them high."},{"In SEQ they jump","to the next shelf."}},
    [H_WHITE]={"WHITE KEYS",{"Play any of them!","Every white key fits","the raga."},{"In KRITI, play 3 notes","and wait. It sings them!"}},
    [H_BLACK]={"BLACK KEYS",{"Little tunes of the raga,","ready to play.",0},{"Two of them climb up","and down the raga."}},
};
_Static_assert(sizeof help_pages/sizeof *help_pages==HELP_PAGES,"a page for each");

static void help_go(int p)
{
    studio.row=p;
    ann_say(help_pages[p].name,0,ANN_NOW);
}

static void help_input(uint32_t down,uint32_t keys)
{
    static const uint8_t button[NB]={[B_FX]=H_FX,[B_SEL]=H_SCL,[B_ENV]=H_ENV,[B_LFO]=H_LFO,[B_EDIT]=H_EDIT,[B_GLO]=H_GLO,
        [B_HOME]=H_HOME,[B_SAVE]=H_SAVE,[B_ARP]=H_ARP,[B_SEQ]=H_SEQ,[B_PLAY]=H_PLAY,[B_REC]=H_REC,[B_OCTDN]=H_OCT,[B_OCTUP]=H_OCT};
    static const uint8_t knob[NE]={[EN_ALGO]=H_ALGO,[EN_PRESET]=H_PRESET,[EN_K1]=H_K1,[EN_K2]=H_K2,[EN_K3]=H_K3,[EN_K4]=H_K4};
    int to=-1;
    for (int r=0;r<NE;r++) {               /* (every knob is read, or its clicks would wait for the stage) */
        int d=plat_enc(r);
        if (d) to=r==EN_SELECT?(studio.row+HELP_PAGES+d%HELP_PAGES)%HELP_PAGES:knob[r];
    }
    for (int i=0;i<NKEYS;i++) if (keys>>i&1) to=KEY_WHITE[i%12]<0?H_BLACK:H_WHITE;
    for (int i=0;i<NB;i++) if (down>>i&1) to=button[i];
    if (down&(1u<<B_SEQ)) {
        studio.page=1;
        ann_say("BACK",0,ANN_NOW);
    } else if (down&(1u<<B_HOME) && studio.row==H_HOME) to_stage();       /* (its page read: it does it) */
    else if (to>=0) help_go(to);
}

static void help_draw(void)
{
    int p=studio.row, w=text_w(&FONT_M,help_pages[p].name), knob=p>=H_PRESET && p<=H_K4;
    char a[12];
    place(0,0,8,0,0);
    cv_begin(240,120,ink);
    int x=120-w/2+(knob?16:0);
    if (knob) {                             /* a knob, or the button itself */
        for (int j=-13;j<=13;j++) for (int i=-13;i<=13;i++)
            if (i*i+j*j<=170) cv_rect(x-20+i,18+j,1,1,i*i+j*j>110?gold:i+j>-3 && i+j<3 && i>0?ivory:bronze);
        ui_text(x,6,&FONT_M,help_pages[p].name,gold,0);
    } else {
        cv_rect(x-11,3,w+22,30,gold);
        cv_rect(x-9,5,w+18,26,ivory);
        ui_text(120,6,&FONT_M,help_pages[p].name,ink,1);
    }
    for (int i=0;i<3;i++) if (help_pages[p].line[i]) ui_text(120,43+25*i,&FONT_C,help_pages[p].line[i],white,1);
    cv_blit(0,0);
    cv_begin(240,120,ink);
    cv_rect(4,4,232,82,plum);
    flower(74,16,gold), flower(166,16,gold);
    ui_text(120,8,&FONT_B,"SECRET",gold,1);
    for (int i=0;i<2;i++) ui_text(120,31+25*i,&FONT_C,help_pages[p].secret[i],white,1);
    ui_text(22,97,&FONT_XS,pr_number(a,p+1),mint,1);
    ui_text(132,97,&FONT_XS,"SELECT NEXT PAGE     SEQ BACK",cream,1);
    cv_blit(0,120);
}
