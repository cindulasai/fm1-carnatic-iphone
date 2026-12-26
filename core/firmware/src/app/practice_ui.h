/* SPDX-License-Identifier: GPL-3.0-only */
static char *pr_number(char *s,int x)
{
    char *a=s;
    if (x<0) { *a++='-'; x=-x; }
    if (x>=100) *a++='0'+x/100;
    if (x>=10) *a++='0'+x/10%10;
    *a++='0'+x%10;
    *a=0;
    return s;
}

static void practice_draw(void)
{
    static const char *const notes[]={"G2","G#2","A2","A#2","B2","C3","C#3","D3","D#3","E3","F3",
        "F#3","G3","G#3","A3","A#3","B3","C4","C#4","D4","D#4","E4"};
    static const char *const first[]={"AUTO","PA","MA","NI 2","NI 3","OFF"};
    static const char *const styles[]={"SOUTH","LONG","EVEN"}, *const clicks[]={"WOOD","BELL","MUTE"};
    static const char *const actions[]={"CLAP","COUNT","WAVE"};
    int page=panel_id(), box=pr_get(PR_BOX)==1, analog=pr_get(PR_BOX)==2, t=(layers&PR_PAUSE)?0:plat_ms()%60000;
    int id=pr_get(PR_TALA), j=pr_get(PR_JATI);
    int beat=pr_meter.beat%pr_cycle(id,j,0).length;
    pr_cycle_t c=pr_cycle(id,j,beat);
    const pr_panel_t *p=&panels[page];
    char v[24];
    cv_begin(240,120,ink);
    place(0,0,8,0,0);
    cv_rect(0,0,240,24,plum);
    ui_text(120,2,&FONT_S,layers&PR_PAUSE?"PAUSED":!page && analog?"ANALOG TANPURA":p->title,silk,1);
    if (tala_focus) {
        ui_text(120,29,&FONT_S,c.name,ivory,1);
        ui_text(91,62,&FONT_M,pr_number(v,beat+1),gold,1);
        ui_text(143,53,&FONT_S,actions[c.action],mint,1);
        if (id>=TALA_N) {
            ui_text(133,77,&FONT_XS,"ALGO JATI",sandal,1);
            ui_text(182,76,&FONT_XS,pr_number(v,pr_laghu(j)),gold,1);
        } else {
            ui_text(132,77,&FONT_XS,"PULSE",sandal,1);
            ui_text(168,77,&FONT_XS,pr_number(v,pr_meter.sub+1),gold,1);
        }
        int step=222/c.length;
        for (int i=0;i<c.length;i++)
            cv_rect(120-step*c.length/2+i*step,105,step-2,7,
                    i==beat?mint:pr_cycle(id,j,i).start?gold:wood);
    } else {
        oval(61,77,53,40,plum);
        oval(61,77,49,38,curl);
        if (box) {
            int h=wave(t,3571,2+pr_get(PR_PUMP)/20);
            for (int a=0;a<6;a++) cv_rect(20,49+a*(6+h/3),81,5+h/3,a&1?rose:bronze);
            cv_rect(15,41,90,12,wood);
            cv_rect(15,81+h,90,26,wood);
            for (int a=0;a<4;a++) {
                oval(30+20*a,93+h,7,7,gold);
                oval(30+20*a,93+h,4,4,pr_meter.ring[a]>.4f?mint:ink);
            }
        } else {
            cm_status_t st={0};
            for (int i=0;i<4;i++) st.tanpura[i]=pr_meter.ring[i];
            st.tanpura[pr_meter.string]+=1;
            place(0,0,10,-29,18);
            drone_player(&st,t);
            place(0,0,8,0,0);
        }
        ui_text(173,32,&FONT_M,notes[pr_get(PR_PITCH)],ivory,1);
        int hz=(int)(1308.1278f*fm_exp2f((pr_get(PR_PITCH)-5+pr_get(PR_FINE)*.01f)/12)+.5f);
        pr_number(v,hz/10);
        int k=hz>=1000?3:2;
        v[k++]='.'; v[k++]='0'+hz%10; v[k++]=' '; v[k++]='H'; v[k++]='Z'; v[k]=0;
        ui_text(173,60,&FONT_B,v,mint,1);
        ui_text(173,83,&FONT_XS,"ALGO FIRST",sandal,1);
        ui_text(173,97,&FONT_B,first[pr_get(PR_FIRST)],gold,1);
    }
    cv_blit(0,0);
    if (tala_focus) {
        cv_begin(72,68,ink);
        study_hand(gesture_beat(id,j,beat),pr_meter.phase,gold);
        cv_blit(0,35);
    }
    cv_begin(240,120,ink);
    if (page==1) cm_tone_text(TN_CHAR,v,sizeof v);
    if (page==1) ui_text(70,2,&FONT_XS,"PRESETS",sandal,1);
    ui_text(page==1?153:120,2,&FONT_XS,page==1?v:page==6?"USE STRINGS IN CONCERT":tala_focus?
        "PRESETS TALA    ENV MASTER":box?"PRESETS  TANPURA / ANALOG":"PRESETS  TO SHRUTI BOX",silk,1);
    for (int i=0;i<4;i++) {
        int key=panel_knob(i), x=30+60*i;
        if (page!=1 && key<0) continue;
        cv_rect(x-28,20,56,47,i==0?pine:curl);
        ui_text(x,24,&FONT_XS,p->label[i],silk,1);
        int value=page==1?cm_tone_get(TN_K1+i):pr_get(key);
        const char *s=pr_number(v,value);
        if (page!=1) {
            if (key==PR_PITCH) s=notes[value];
            if (key==PR_NADAI) s=pr_number(v,pr_div(value));
            if (key==PR_TALA) s=pr_number(v,value+1);
            if (key==PR_STYLE) s=styles[value];
            if (key==PR_CLICK) s=clicks[value];
            if (key==PR_LINK) s=value?"ON":"OFF";
        }
        ui_text(x,41,text_w(&FONT_S,s)>53?&FONT_B:&FONT_S,s,ivory,1);
    }
    ui_text(120,76,&FONT_XS,pr_at[panel_kind()].page?"FX  BACK       SELECT  MORE":
        pr_at[panel_kind()].last>1?"FX  LAST PAGE  SELECT  MORE":"FX  TONE       SELECT  MORE",mint,1);
    ui_text(120,98,&FONT_XS,(layers&3)==3?(tala_focus?"EDIT  DRONE     HOME  EXIT":"EDIT  TALAM     HOME  EXIT"):
            tala_focus?"ARP  ADD DRONE    HOME  EXIT":"SEQ  ADD TALAM    HOME  EXIT",gold,1);
    message_box(30);
    cv_blit(0,120);
}
