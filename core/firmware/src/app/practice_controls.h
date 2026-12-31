/* SPDX-License-Identifier: GPL-3.0-only */
static int layers, tala_focus;
static struct { int8_t page, last; } pr_at[3];   /* the strings', the shruti box's, the talam's: open, last but the first */
typedef struct { const char *title; int base; const char *label[4]; } pr_panel_t;
static const pr_panel_t panels[]={
    {"TANPURA",PR_PITCH,{"PITCH","FINE","SPEED","LEVEL"}},
    {"STRING TONE",-1,{"JAWARI","PLUCK","BRIGHT","DECAY"}},
    {"STRING LEVELS",PR_GAIN,{"FIRST","SA 1","SA 2","LOW SA"}},
    {"STRING CENTS",PR_CENTS,{"FIRST","SA 1","SA 2","LOW SA"}},
    {"PLUCKING",PR_STYLE,{"CYCLE","TOUCH","NOISE","VARY"}},
    {"RESONANCE",PR_BODY,{"BODY","WARM","WIDTH","SPACE"}},
    {"CONCERT",PR_LINK,{"LINK","","",""}},
    {"SHRUTI BOX",PR_PITCH,{"PITCH","FINE","PUMP","LEVEL"}},
    {"BELLOWS",PR_AIR,{"AIR","REED","PUMP","BEATS"}},
    {"TALAM",PR_BPM,{"BPM","TALA","NADAI","LEVEL"}},
    {"TALAM SOUND",PR_CLICK,{"SOUND","ACCENT","SUB","TONE"}}
};
static int panel_kind(void) { return tala_focus?2:pr_get(PR_BOX)==1; }
static void panel_turn(int page)
{
    int k=panel_kind();
    pr_at[k].page=(int8_t)page;
    if (page) pr_at[k].last=(int8_t)page;
}
static int panel_id(void)
{
    static const int box_pages[]={7,8,2,3,5};
    int k=panel_kind(), page=pr_at[k].page;
    return k==2?9+page:k?box_pages[page]:page;
}
static int panel_knob(int i)
{
    int page=panel_id();
    if (page==7 && i==2) return PR_PUMP;
    if (page==6 && i) return -1;
    return panels[page].base+i;
}

/* what practice passes on to the raga: ENV's pitch is its sruti and ENV's level its tanpura level; LFO's tala is its tala,
 * where the concert has that one, and LFO's tempo its kalam (as far as the kalam goes, 40 to 120) */
static void drone_follow(int id)
{
    if (id==PR_TALA && pr_get(PR_TALA)<TALA_N) cm_set(CP_TALA,pr_get(PR_TALA));
    if (id==PR_BPM) cm_set(CP_KALAM,pr_get(PR_BPM));
    if (id==PR_PITCH) cm_set(CP_SRUTI,(pr_get(PR_PITCH)+7)%12);       /* (PITCH 5 is C) */
    if (id==PR_LEVEL) cm_set(CP_TANPURA,pr_get(PR_LEVEL));
}

static int practice_input(uint32_t down)
{
    if (down&((1u<<B_ENV)|(1u<<B_LFO))) {
        int bit=down&(1u<<B_ENV)?PR_DRONE:PR_TALAM;
        layers^=bit;
        if (!(layers&3)) layers=0;
        tala_focus=(layers&3)==3?bit==PR_TALAM:!!(layers&PR_TALAM);
        ui.say_t=0;
        ui.page=PAGE_MAIN;
        cm_tone_part(layers?PART_DRONE:PART_LEAD);
        pr_switch(layers);
        ann_say(!layers?"CONCERT":tala_focus?"TALAM":pr_get(PR_BOX)==1?"SHRUTI BOX":"TANPURA",0,ANN_NOW);
        return 1;
    }
    if (!layers) return 0;
    if (down&(1u<<B_PLAY)) {
        layers^=PR_PAUSE;
        pr_switch(layers);
    }
    if ((layers&3)==3 && (down&(1u<<B_SEL))) tala_focus=!tala_focus;
    if (down&(1u<<B_FX)) {                /* the first page, or back to the last used */
        int k=panel_kind();
        panel_turn(pr_at[k].page?0:pr_at[k].last?pr_at[k].last:1);
    }
    for (int r=0;r<NE;r++) {
        int d=plat_enc(r);
        if (!d) continue;
        d=d>1000?1000:d< -1000?-1000:d;
        if (r==EN_SELECT) {
            int n=tala_focus?2:pr_get(PR_BOX)==1?5:7;
            panel_turn((pr_at[panel_kind()].page+n+d%n)%n);
        } else if (r==EN_ALGO) {
            int id=tala_focus?PR_JATI:PR_FIRST;
            if (!tala_focus || pr_get(PR_TALA)>=TALA_N) pr_set(id,pr_get(id)+d);
        } else if (panel_id()==1) tone_encoder(r,d);
        else if (r==EN_PRESET) {
            if (tala_focus) { pr_set(PR_TALA,pr_get(PR_TALA)+d); drone_follow(PR_TALA); }
            else pr_set(PR_BOX,pr_get(PR_BOX)+d);
        } else {
            int id=panel_knob(r-EN_K1);
            if (id>=0) { pr_set(id,pr_get(id)+d); drone_follow(id); }
        }
    }
    return 1;
}
