/* SPDX-License-Identifier: GPL-3.0-only */
/* The same stage, face and hand as the concert. In the reply half
 * the pupil silently marks the phrase, leaving room for the learner. */
static void classroom(int turn,int action,int phase,int degree,int beat)
{
    int t=(int)(ui.last_draw%3600000u);
    place(0,0,8,0,0);
    occasion=0;
    backdrop(t);
    int big=studio.page==2 && studio.mode!=PROGRESS;
    for (int kid=0;kid<2;kid++) {
        int x=kid?182:56, y=(kid?57:50)+(big?13:0), active=turn==kid;
        int pulse=inflection(phase,100,3);
        int dir=kid?-1:1;
        int blink=kid?t%3071<100:t%3811<110;
        expression_t a={.look=dir,.closed=blink,.smile=!active || studio.result>0,
                        .brow=active && phase<25};
        if (active) {
            oval(x,y+3,big?30:24,big?30:24,turn?mint:gold);
            oval(x,y+3,big?29:23,big?29:23,turn?pine:wood);
        }
        place(x,y,(kid?8:9)+(big?3:0),0,0);
        pose.face=&a;
        pose.shoulder=y+12;
        pose.child=kid;
        pose.sway=wave(t,kid?2400:3150,48);
        pose.dip=active?-12*degree-16*pulse:wave(t,2150,28)+16*pulse;
        seated(x,y,2,!kid,kid?peacock:lotus,honey);
        face(x,y,kid?14:15,!kid,dir,blink,active?1+(phase<45):0,VX_VEENA,honey);
        if (beat) singer_tala(x,y,action,phase,honey);
        else arm(x-13,y+17,x-25,y+34,x-16,y+42,honey);
        int cue=active?8+degree+2*pulse:!kid && turn==1?13+pulse:0;
        arm(x+13,y+17,x+26,y+36-cue/3,x+21+cue/3,y+43-cue,honey);
        place(0,0,8,0,0);
    }
    if (turn>=0) {
        cv_rect(88,37,64,21,ink);
        ui_text(120,40,&FONT_XS,turn?"YOUR TURN":"LISTEN",turn?mint:gold,1);
    }
    if (beat) {
        char b[12];
        oval(120,80,16,15,turn?mint:gold);
        oval(120,80,14,13,ink);
        ui_text(120,71,&FONT_B,pr_number(b,beat),ivory,1);
    } else {
        flower(120,76,gold);
    }
}

/* words over the figures: on ink, or they are lost in the mats */
static void on_mat(int x,int y,const char *s,uint16_t c)
{
    int w=text_w(&FONT_XS,s);
    cv_rect(x-w/2-4,y,w+8,14,ink);
    ui_text(x,y,&FONT_XS,s,c,1);
}
#include "coach_ui.h"
#include "about_ui.h"
#include "help_ui.h"
static void menu_draw(void)
{
    static const char *const help[]={"TUNE THE SECOND NOTE TO THE FIRST","WHICH SWARA DID YOU HEAR?",
        "SWARA PATTERNS IN THE SEVEN TALAS","FIRST SONGS, LINE BY LINE","WHICH RAGA IS THIS?",
        "HIGH AND LOW REGISTERS","SIX IDEAS FOR YOUR OWN SWARAS","YOUR RESULTS SO FAR",
        "LISTEN, THEN SING OR PLAY IT BACK","FIND THE NOTE LEFT OUT","THE SAME PHRASE, PLAIN AND ORNAMENTED",
        "A GUIDED SESSION, 5 TO 30 MINUTES","TWO SWARAJATIS, LINE BY LINE","VARNAMS, LINE BY LINE",
        "A RAGA'S NOTES, REST NOTES, PHRASES","TWO NEAR RAGAS, SIDE BY SIDE","QUESTIONS THAT FOLLOW YOUR LEVEL",
        "TAP THE CLOSING PATTERN BACK","ONE ORNAMENT AT A TIME","HOW AN IDEA GROWS",
        "KEEP THE BEAT IN 42 TALAS","THANKS AND CREDITS","CLEAR SAVED SETTINGS","THE FIRST LESSONS, STEP BY STEP",
        "TOUCH ANYTHING, SEE WHAT IT DOES"};
    char a[12];
    int row,g=group_of(studio.mode,&row),first=1;                /* (HELP has no number) */
    for (int i=1;i<g;i++) first+=groups[i].n;
    cv_begin(240,194,ink);
    cv_rect(0,0,240,30,plum);
    ui_text(28,9,&FONT_XS,"< OCT -",gold,1);
    ui_text(120,5,&FONT_B,groups[g].name,silk,1);
    ui_text(212,9,&FONT_XS,"OCT + >",gold,1);
    for (int i=0;i<groups[g].n;i++) {
        int y=35+22*i;
        if (i==row) cv_rect(6,y,228,21,ivory);
        ui_text(24,y+5,&FONT_XS,g?pr_number(a,first+i):"?",i==row?bronze:sandal,1);
        ui_text(44,y+3,&FONT_S,courses[groups[g].at[i]],i==row?ink:silk,0);
    }
    if (g==GROUPS-1) {
        int total=journey_total();
        ui_text(24,116,&FONT_XS,"LEVEL",sandal,0);
        ui_text(110,116,&FONT_XS,level_name[journey_level(total)],gold,0);
        ui_text(24,134,&FONT_XS,"FLOWERS",sandal,0);
        ui_text(110,134,&FONT_XS,pr_number(a,total),mint,0);
        ui_text(24,152,&FONT_XS,"REVISE NEXT",sandal,0);
        ui_text(110,152,&FONT_XS,courses[journey_revise()],mint,0);
    }
    cv_blit(0,0);
    cv_begin(240,46,ink);
    ui_text(120,4,&FONT_XS,help[studio.mode],mint,1);
    ui_text(120,27,&FONT_XS,"SELECT CHOOSE    PLAY OPEN",gold,1);
    cv_blit(0,194);
}
static void studio_draw(void)
{
    static const char *const prompts[]={"CHANGE ONE RHYTHM","SING SOFT THEN STRONG","LENGTHEN THE FIRST NOTE",
        "MOVE ONE HOLD","LAND WITH THE BEAT","REPLY IN YOUR OWN WAY"};
    int m=studio.mode, s=studio.set, row=studio.row;
    if (studio.page==1) { menu_draw(); return; }
    if (studio.page==3) { about_draw(); return; }
    if (studio.page==4) { reset_draw(); return; }
    if (studio.page==6) { help_draw(); return; }
    if (studio.page==2 && m>=ECHO) { coach_draw(); return; }
    char a[12];
    int stage=m==PROGRESS?120:157;
    cv_begin(240,stage,ink);
    int step=cm_lesson_step(), phase=cm_school_phase();
    const raga_t *g=raga_get(studio.id);
    drill_t d;
    int echo=0, pos=0, beat=0;
    pr_cycle_t c={0};
    if (m==PROGRESS) classroom(-1,0,0,0,0);
    else if (quiz(m)) {
        d=drill_make(g,m,s,row);
        classroom(studio.result?-1:step>=d.n,0,phase,0,0);
    } else {
        d=drill_make(g,m,s,row);
        step%=2*d.n;
        pos=step%d.n;
        echo=step>=d.n;
        beat=step%pr_cycle(d.meter,d.jati,0).length;
        c=pr_cycle(d.meter,d.jati,beat);
        classroom(echo,gesture_beat(d.meter,d.jati,beat),phase,d.notes[pos],beat+1);
    }
    cv_rect(0,0,240,24,plum);
    guide_line(1,courses[m],silk);
    if (stage==157 && m!=IDENTIFY) raga_number(studio.id,21,4,mint);
    if (stage==157) {
        char voice[24];
        voice_label(voice,sizeof voice,0);
        on_mat(120,124,voice,ivory);
        cv_rect(0,140,240,17,ink);
        if (!quiz(m)) {
            ui_text(56,141,&FONT_XS,m==GEETHAM?songs[s].name:
                    m==OCTAVES?(s<5?"UPPER":"LOWER"):c.name,silk,1);
            ui_text(174,141,&FONT_XS,g->name,mint,1);
            if (m!=ALANKARA) ui_text(120,105,&FONT_XS,c.name,ivory,1);
        } else if (m==EAR) {
            ui_text(45,141,&FONT_XS,"PRESETS RAGA",gold,1);
            ui_text(160,141,&FONT_XS,g->name,mint,1);
        }
    }
    cv_blit(0,0);
    cv_begin(240,240-stage,ink);
    if (m==PROGRESS) {
        for (int i=0;i<3;i++) {
            int y=i*16;
            ui_text(6,y,&FONT_XS,courses[i==2?IDENTIFY:i],ivory,0);
            ui_text(151,y,&FONT_XS,pr_number(a,record.right[i]),mint,1);
            ui_text(179,y,&FONT_XS,"/",sandal,1);
            ui_text(208,y,&FONT_XS,pr_number(a,record.tries[i]),silk,1);
        }
        cv_rect(0,49,240,1,gold);
        for (int i=ALANKARA,j=0;i<PROGRESS;i++) if (!quiz(i)) {
            int y=51+j++*12;
            ui_text(5,y,&FONT_XS,courses[i],ivory,0);
            for (int k=0;k<drill_sets(i);k++)
                cv_rect(114+(drill_sets(i)>10?11:12)*k,y+2,9,9,*rec_mark(i,k)?mint:plum);
        }
    } else if (quiz(m)) {
        int answer=studio.result!=0;
        if (m==MATCH) {
            int err=studio.offset+studio.tune;
            ui_text(120,0,&FONT_XS,answer?"ANSWER":step==0?"REFERENCE SA":step==1?"YOUR PITCH":"COMPARE",mint,1);
            cv_rect(0,16,240,23,ivory);
            guide_line(16,pr_number(a,answer?err:studio.tune),ink);
            ui_text(120,39,&FONT_XS,answer?(studio.result>0?"CORRECT":err<0?"CENTS FLAT":"CENTS SHARP"):
                    "K2 TUNE IN CENTS",gold,1);
        } else {
            for (int i=0;i<(m==EAR?8:3);i++) {
                int x=m==EAR?60*(i%4):0,y=m==EAR?25*(i/4):17*i;
                int active=i==studio.guess, right=answer && i==studio.target;
                uint16_t fg=right || active?ink:ivory;
                cv_rect(x+1,y,m==EAR?58:238,m==EAR?23:16,right?mint:active?gold:plum);
                if (m==EAR) ui_text(x+30,y+4,&FONT_XS,i==7?"HIGH SA":raga_swara_name(g,i),fg,1);
                else {
                    raga_number(studio.choices[i],27,y+1,fg);
                    ui_text(141,y+1,&FONT_XS,raga_get(studio.choices[i])->name,fg,1);
                }
            }
        }
        ui_text(120,52,&FONT_XS,answer?(studio.result>0?"ANSWER CORRECT   PLAY NEXT":m==MATCH?"NOT YET   PLAY NEXT":"ANSWER IN GREEN   PLAY NEXT"):
                m==MATCH?"PLAY CHECK   ALGO REPLAY":"SELECT ANSWER   PLAY CHECK",gold,1);
    } else {
        cv_rect(0,0,240,39,ivory);
        int w=232/d.n;
        for (int i=0;i<d.n;i++) {
            int x=120+(2*i+1-d.n)*w/2, l=d.notes[i],held=d.holds>>i&1;
            char ch[]={held?',':raga_swara_name(g,l)[0],0};
            if (i==pos) cv_rect(x-w/2,0,w,39,echo?mint:gold);
            if (i && pr_cycle(d.meter,d.jati,i%c.length).start) cv_rect(x-w/2,4,1,31,bronze);
            ui_text(x,9,&FONT_C,ch,ink,1);
            if (!held && (l<0 || l>=g->n)) cv_rect(x-2,l<0?33:2,4,4,ink);
        }
        for (int i=0;i<c.length;i++)
            cv_rect(4+i*232/c.length,40,232/c.length-2,4,i==beat?mint:pr_cycle(d.meter,d.jati,i).start?gold:wood);
        ui_text(4,46,&FONT_XS,m==KALPANA?prompts[s]:m==GEETHAM?"ALGO SONG   SELECT LINE":
                "ALGO SET   SELECT LINE",sandal,0);
        if (m==KALPANA) {
            ui_text(164,46,&FONT_XS,"ALGO",sandal,1);
            ui_text(198,46,&FONT_XS,pr_number(a,s+1),silk,1);
            ui_text(214,46,&FONT_XS,"/ 6",sandal,1);
        } else {
            ui_text(166,46,&FONT_XS,"LINE",sandal,1);
            ui_text(190,46,&FONT_XS,pr_number(a,row+1),silk,1);
            ui_text(202,46,&FONT_XS,"/",sandal,1);
            ui_text(216,46,&FONT_XS,pr_number(a,drill_rows(m,s)),silk,1);
        }
        ui_text(99,65,&FONT_XS,studio.saved?(studio.saved>0?"SAVED":"FLASH ERROR"):
                studio.flow?"PRESETS RAGA   K3 AUTO   K1 BPM":"PRESETS RAGA   K3 LOOP   K1 BPM",gold,1);
        ui_text(214,65,&FONT_XS,pr_number(a,studio.bpm),silk,1);
    }
    if (m==PROGRESS || quiz(m))
        ui_text(120,m==PROGRESS?101:68,&FONT_XS,studio.saved?(studio.saved>0?"SAVED":"FLASH ERROR"):
                m==PROGRESS?"SEQ BACK    PLAY RESET    HOME EXIT":tempo_shown(studio.bpm,"ALGO REPLAY   K4 TONE   SEQ BACK"),mint,1);
    cv_blit(0,stage);
}
