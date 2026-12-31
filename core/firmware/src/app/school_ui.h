/* SPDX-License-Identifier: GPL-3.0-only */
static void study_index(int x,int value,int count)
{
    char pair[]="00/00";
    pair[0]+=value/10; pair[1]+=value%10;
    pair[3]+=count/10; pair[4]+=count%10;
    ui_text(x,14,&FONT_S,pair,white,1);
}

/* Right hand viewed from above the lap. The thumb changes sides on
 * the outward turn. Count from the little finger toward the middle. */
static void study_hand(int beat,int phase,uint16_t accent)
{
    int wave=beat<0, tap=beat>0;
    int lift=phase<50 ? phase/7 : (100-phase)/7;
    int turn=wave ? (phase<30 ? 10-2*phase/3 : phase>70 ? 2*(phase-70)/3-10 : -10) : 10;
    int dir=turn<0?-1:1, width=dir*turn;
    int x=38+(wave?lift:0), y=44-(tap?0:lift*3/2);
    place(0,0,8,0,0);
    oval(40,61,27,4,plum);
    cv_rect(x-10,y+6,21,13,honey.skin);
    cv_rect(x-11,y+13,23,3,gold);
    cv_rect(x-11,y+16,23,2,rose);
    for (int i=0;i<4;i++) {
        int active=tap && 4-i==beat;
        int u=x+turn*(8*i-12)/10, v=x+turn*(10*i-15)/10;
        int top=y-(i==3?19:i==1?30:26)+(active?7-lift:0);
        uint16_t c=active?accent:honey.light;
        stroke(u,y-4,v,top,3,c);
        oval(v,top,3,3,c);
        if (turn>0) oval(v,top+1,2,2,active?ivory:honey.skin);
        if (active) {
            oval(v,top-8,4,4,accent);
            cv_line(v,top-5,v,top-3,accent);
        }
    }
    stroke(x-12*turn/10,y+5,x-24*turn/10,y-8,4,honey.skin);
    oval(x-24*turn/10,y-8,4,4,honey.skin);
    oval(x,y,6+width,13,honey.skin);
    cv_rect(x-5-width,y-8,11+2*width,10,honey.skin);
    if (turn < -5) {
        cv_line(x-9,y-3,x+4,y+1,wood);
        cv_line(x+4,y+1,x+8,y+6,wood);
        cv_line(5,26,13,18,accent);
        cv_line(13,18,7,18,accent);
        cv_line(13,18,13,24,accent);
    } else if (!tap && !wave && phase<30) {
        for (int side=-1;side<=1;side+=2) {
            stroke(x+side*20,y+6,x+side*29,y+3,1,accent);
            stroke(x+side*20,y+10,x+side*27,y+13,1,accent);
        }
    }
}

/* One manuscript line. Single bars divide Adi into 4+2+2, commas extend a
 * note and dots distinguish the two Sa registers. */
static void book_line(const raga_t *g,int ex,int row,int pos,int done,uint16_t color)
{
    cv_rect(1,76,238,43,ivory);
    place(0,0,8,0,0);
    for (int h=0;h<2;h++) {
        int8_t notes[8];
        unsigned holds=school_line(g,study_series(),ex,(row&~1)+h,notes);
        for (int j=0;j<8;j++) {
            /* Fixed centres keep the four groups aligned even on long
             * holds. Use the antialiased Barlow face at its native size. */
            int i=8*h+j, x=7+120*h+13*j+4*(j>=4)+4*(j>=6);
            int held=(holds>>j)&1, active=!done && i==pos;
            char mark[]={held?',':raga_swara_name(g,notes[j])[0],0};
            if (active) {
                cv_rect(x-6,80,13,35,color);
                cv_rect(x-4,78,9,39,color);
            }
            ui_text(x,86,&FONT_C,mark,ink,1);
            if (!held && (notes[j]<0 || notes[j]>=g->n)) oval(x,notes[j]>=g->n?82:112,2,2,ink);
            if (active) {
                ui_text(179,51,&FONT_C,raga_phrase_name(g,notes,8,j),white,1);
                if (held) ui_text(219,55,&FONT_XS,"HOLD",mint,1);
            }
        }
        cv_rect(54+120*h,86,1,22,bronze);
        cv_rect(84+120*h,86,1,22,bronze);
        cv_rect(114+120*h,86,1,22,bronze);
        cv_rect(117+120*h,86,1,22,bronze);
    }
}

static void study_draw(void)
{
    const raga_t *g=raga_get(study_id());
    int step=cm_lesson_step(), beat=(step>>study.speed)%8;
    int done=cm_book_done(), ex=cm_book_ex();
    int answer=study.part!=1 && step>=16;
    uint16_t color=answer?mint:gold;
    char a[8];
    int n=school_count(g,study_series(),ex);
    int row=cm_school_line()%n;

    cv_begin(240,120,ink);
    cv_rect(0,0,240,35,plum);
    ui_text(40,1,&FONT_XS,"OCT - / +",cream,1);
    ui_text(120,1,&FONT_XS,"ALGO SET",cream,1);
    ui_text(200,1,&FONT_XS,"SELECT LINE",cream,1);
    ui_text(40,14,&FONT_S,subjects[study.mode],white,1);
    study_index(120,ex+1,school_sets(g,study_series()));
    study_index(200,row/2+1,n/2);
    ui_text(120,36,text_w(&FONT_B,g->name)>145?&FONT_XS:&FONT_B,g->name,white,1);
    raga_number(study_id(),21,36,white);
    ui_text(74,53,&FONT_S,done?"DONE":answer?"YOUR TURN":"LISTEN",done?mint:color,1);
    book_line(g,ex,row,step%16,done,color);
    cv_blit(0,0);
    cv_begin(240,120,ink);
    if (!done) study_hand(gesture_beat(TALA_ADI,1,beat),cm_school_phase(),color);
    else ui_text(38,24,&FONT_B,"REPLAY",mint,1);
    ui_text(97,2,&FONT_B,"ADI",white,1);
    for (int i=0;i<8;i++) {
        int x=85+i*19+(i>=4?5:0)+(i>=6?5:0);
        if (!done && i==beat) oval(x,44,9,10,color);
        ui_text(x,36,&FONT_B,pr_number(a,i+1),!done && i==beat?ink:white,1);
    }
    /* Chatusra laghu I4 and two drutams O O above the eight pulses. */
    for (int i=0;i<3;i++) {
        int x=i==0?113:i==1?175:218;
        uint16_t c=(beat<4?0:beat<6?1:2)==i?color:cream;
        if (!i) {
            cv_rect(x-4,18,2,12,c);
            ui_text(x+4,22,&FONT_XS,"4",c,1);
        } else {
            oval(x,24,5,5,c);
            oval(x,24,3,3,ink);
        }
        int w=i?18:37;
        cv_rect(x-w,57,2*w,2,c);
    }
    cv_rect(0,68,240,1,plum);
    ui_text(30,73,&FONT_XS,"K1 BPM",cream,1);
    ui_text(30,86,&FONT_B,pr_number(a,study.bpm),white,1);
    ui_text(90,73,&FONT_XS,"K2 SPEED",cream,1);
    ui_text(90,86,&FONT_B,study.speed==0?"1X":study.speed==1?"2X":"4X",white,1);
    ui_text(200,73,&FONT_XS,"K4 TONE",cream,1);
    char voice[24];
    voice_label(voice,sizeof voice,0);
    if (text_w(&FONT_XS,voice)>58) voice_label(voice,sizeof voice,1);
    for (int n=0;text_w(&FONT_XS,voice)>66;voice[n]=0) { for (n=0;voice[n];) n++; n--; }     /* (JALATHARANGAM: its beginning) */
    ui_text(200,86,&FONT_XS,voice,white,1);
    ui_text(142,73,&FONT_XS,"K3 LINE",cream,1);
    ui_text(142,86,&FONT_B,study.flow?"AUTO":"LOOP",white,1);
    static const char *const part_foot[]={"SCL LISTEN + YOUR TURN   SEQ BACK","SCL LISTEN ONLY   SEQ BACK","SCL YOUR TURN ONLY   SEQ BACK"};
    ui_text(120,106,&FONT_XS,cm_held()?"PAUSED   PLAY GOES ON":part_foot[study.part],gold,1);
    message_box(34);
    cv_blit(0,120);
}
