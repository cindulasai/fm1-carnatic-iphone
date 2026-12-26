/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1 Carnatic panel and screen. Unity-built after gfx.c (drawing) and announce.c; shared with the host simulator.
 *
 *   PRESETS raga · ALGORITHM tala · SELECT stage · KNOB 1 kalam · KNOB 2 gamaka · KNOB 3 sruti · KNOB 4 lead voice
 *   SCL: scale and mix (knobs 1-4: tanpura, mridangam, lead, reverb) · HOME: a new piece · SAVE: keep the settings
 *   FX: the tone page (SELECT part, PRESETS type, ALGORITHM violin level, knobs 1-4 tone)
 *   PLAY: start / stop · OCT- / OCT+: the keys' octave · keys: swaras (snapped to the raga) */
#include <stddef.h>
#include "../dsp/composer.h"
#include "../dsp/fastmath.h"
#include "../dsp/raga.h"
#include "../dsp/tala.h"
#include "../dsp/voices.h"
#include "catalog.h"
#include "keymap.h"
#include "school_controls.h"

volatile uint32_t ui_gain_q12 = 4096u;   /* the platform scales the output by it (a fade) */

enum { PAGE_MAIN, PAGE_NOTES, PAGE_TONE, PAGE_SCALE };
static struct {
    uint32_t btn_prev, keys_prev;
    int8_t octave;                       /* the keys' octave shift, -1..1 */
    int8_t semi[32];                     /* the note each key went down as (let go as the same, whatever turned since) */
    uint8_t page;
    uint8_t playing, paused;
    uint32_t ends;                       /* the mangalams seen to their end (cm_status ends) */
    char say_a[24], say_b[24];
    uint32_t say_t;
    uint32_t last_draw;
} ui;

static uint16_t bg_col = RGB(30, 13, 32), fg_col = RGB(255, 243, 208), acc_col = RGB(255, 180, 46),
                dim_col = RGB(211, 147, 95);

static void ui_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c, int centred)
{
    int32_t w = text_w(f, s);
    if (centred)
        x -= w / 2;
    cv_text(x, y, f, s, c);
#ifdef EN_HOST
    host_text(s, (int)x, (int)w);
#endif
}

/* Gold for the control, cream for what it does or its value: '^' switches between them, cream first. */
static int ui_control(int x, int y, const char *s, int centred)
{
    char t[2][64];                         /* the whole text, and the run being drawn */
    int i, n = 0, k = 0, at, c = 0;
    for (i = 0; s[i] && n < 63; i++)
        if (s[i] != '^') t[0][n++] = s[i];
    t[0][n] = 0;
    n = text_w(&FONT_XS, t[0]);
    at = x -= centred ? n / 2 : 0;
    for (i = 0;; i++) {
        if (s[i] && s[i] != '^' && k < 63) { t[1][k++] = s[i]; continue; }
        t[1][k] = 0;
        cv_text(at, y, &FONT_XS, t[1], c ? acc_col : fg_col);
        at += text_w(&FONT_XS, t[1]);
        if (!s[i]) break;
        k = 0;
        c = !c;
    }
#ifdef EN_HOST
    host_text(t[0], x, n);
#endif
    return n;
}

/* ------------------------------------------------------------------ settings ---
 * The knobs (every parameter) and the keys' octave, saved by SAVE and restored at boot. A Carnatic signature and a
 * checksum: anything else in the object (another firmware's project, torn or corrupt bytes) leaves the defaults. */
#define SET_MAGIC 0x314E5243u              /* "CRN1" */
typedef struct {
    uint32_t magic;
    uint16_t n, sum;                       /* parameters; checksum of the rest */
    int16_t par[CP_NPARAMS];
    int8_t octave;
    uint8_t forget;                        /* MEM_KEEP less the Memory (0 in a save from before it: kept) */
    uint8_t pad[4];                        /* (to 36 B: no hidden padding) */
} settings_t;
typedef char set_size_check[sizeof(settings_t) == 36 ? 1 : -1];   /* 36 B: S5 cuts it to 33 */
static settings_t set_now;                 /* what settings_apply gives the engine */

static uint16_t set_sum(const settings_t *t)
{
    uint32_t h = 2166136261u, i;
    for (i = 0; i < CP_NPARAMS; i++)
        h = (h ^ (uint16_t)t->par[i]) * 16777619u;
    h = (h ^ (uint8_t)t->octave) * 16777619u;
    h ^= t->forget * 0x9E3779B1u;          /* (0: the sum of the saves before it) */
    return (uint16_t)(h ^ h >> 16);
}

static void set_defaults(void)
{
    int p;
    set_now.magic = SET_MAGIC;
    set_now.n = CP_NPARAMS;
    for (p = 0; p < CP_NPARAMS; p++)
        set_now.par[p] = cm_param(p)->def;
    set_now.octave = 0;
    set_now.forget = 0;
}

static int first_raga(void) { return (int)(plat_random() % (uint32_t)RAGA_N); }   /* nothing saved: any raga */

int settings_load(void)
{
    settings_t t;
    int p;
    set_defaults();
    set_now.par[CP_RAGA] = (int16_t)first_raga();
    if (plat_store_load(OBJ_PROJ, &t, sizeof t) != (int)sizeof t || t.magic != SET_MAGIC || t.n != CP_NPARAMS ||
        t.sum != set_sum(&t) || t.octave < -1 || t.octave > 1 || t.forget >= MEM_N)
        return -1;
    for (p = 0; p < CP_NPARAMS; p++)
        if (t.par[p] < cm_param(p)->lo || t.par[p] > cm_param(p)->hi)
            return -1;
    set_now = t;
    return 0;
}

typedef struct { uint32_t magic, sum; practice_t data; } practice_save_t;
static uint32_t practice_sum(const practice_t *p)
{
    uint32_t h=2166136261u;
    for (int i=0;i<PR_COUNT;i++) h=(h^(uint16_t)p->v[i])*16777619u;
    return h;
}
#define PRACTICE_MAGIC 0x31525043u
#include "anchor.h"
static int settings_store(void)
{
    int p;
    set_now.magic = SET_MAGIC;
    set_now.n = CP_NPARAMS;
    for (p = 0; p < CP_NPARAMS; p++)
        set_now.par[p] = (int16_t)(p==CP_VOICE?concert_lead():cm_get(p));
    set_now.octave = ui.octave;
    set_now.forget = (uint8_t)(MEM_KEEP - cm_memory_get());
    memset(set_now.pad, 0, sizeof set_now.pad);
    set_now.sum = set_sum(&set_now);
    return plat_store_save(OBJ_PROJ, &set_now, sizeof set_now);
}
static int fx_part;                        /* the part FX was left at (PART_*); another instrument chosen: the lead */
static int raga_kept=-1;                   /* the raga the next power-on starts in, and fx_part << 8 */
static int raga_note_now(void) { return cm_get(CP_RAGA)|fx_part<<8; }
static int16_t pr_kept[PR_COUNT];
static int pr_at_note;                     /* a drone or talam setting changed: which (0x2000 + it), then its value (0x6000 + it) */
static void practice_note(uint32_t v)
{
    if (v>=0x4000) { if (pr_at_note>=0 && pr_at_note<PR_COUNT) pr_set(pr_at_note,(int)v-0x6000); }
    else if (v>=0x2000) pr_at_note=(int)(v&0x1FFF);
    else raga_kept=(int)v;
}
static int practice_store(void)
{
    practice_save_t pr={0};
    pr.magic=PRACTICE_MAGIC;
    for (int i=0;i<PR_COUNT;i++) pr.data.v[i]=pr_get(i);
    pr.sum=practice_sum(&pr.data);
    if (plat_store_save(OBJ_SCENE2,&pr,sizeof pr)!=0) return -1;
    for (int i=0;i<PR_COUNT;i++) pr_kept[i]=pr.data.v[i];
    pr_at_note=-1;
    raga_kept=raga_note_now();
    return plat_store_note(OBJ_SCENE2,(uint32_t)raga_kept);
}
static void raga_keep(uint32_t now)        /* the raga and FX part chosen, 2 s after the last turn, for the next power-on */
{
    static uint32_t since;
    static int seen;
    int id=raga_note_now();
    if (id!=seen) {
        seen=id;
        since=now;
    } else if (id!=raga_kept && now-since>=2000u) {
        raga_kept=id;                      /* (no room left: written afresh, once) */
        if (plat_store_note(OBJ_SCENE2,(uint32_t)id)) practice_store();
    }
}
static void practice_keep(uint32_t now)    /* 2 s after the last change, one a frame; no erase */
{
    static int16_t seen[PR_COUNT];
    static uint32_t since;
    int moved=0;
    for (int i=0;i<PR_COUNT;i++) if (seen[i]!=pr_get(i)) { seen[i]=(int16_t)pr_get(i); moved=1; }
    if (moved) since=now;
    else if (now-since>=2000u)
        for (int i=0;i<PR_COUNT;i++) {
            if (seen[i]==pr_kept[i]) continue;
            int bad=pr_at_note!=i && plat_store_note(OBJ_SCENE2,0x2000u+(uint32_t)i);
            pr_at_note=i;
            pr_kept[i]=seen[i];
            if (bad || plat_store_note(OBJ_SCENE2,(uint32_t)(0x6000+seen[i]))) practice_store();
            break;
        }
}
int settings_save(void) { return anchor_save() != 0 || settings_store() != 0 || practice_store() != 0 ? -1 : 0; }

void settings_apply(void)
{
    int p;
    anchors_load();
    if (set_now.magic != SET_MAGIC)
        set_defaults();
    for (p = 0; p < CP_NPARAMS; p++)
        cm_set(p, set_now.par[p]);
    ui.octave = set_now.octave;
    cm_memory(MEM_KEEP - set_now.forget);
    anchors_apply();
    practice_save_t pr;
    int ours=plat_store_load(OBJ_SCENE2,&pr,sizeof pr)==(int)sizeof pr &&
        pr.magic==PRACTICE_MAGIC && pr.sum==practice_sum(&pr.data);
    if (ours)
        for (int i=0;i<PR_COUNT;i++) pr_set(i,pr.data.v[i]);
    uint32_t used=0;
    raga_kept=pr_at_note=-1;
    if (ours) plat_store_noted(OBJ_SCENE2,&used,practice_note);
    for (int i=0;i<PR_COUNT;i++) pr_kept[i]=(int16_t)pr_get(i);
    if (raga_kept>=0 && (raga_kept&255)<RAGA_N && raga_kept>>8<PART_COUNT) {
        fx_part=raga_kept>>8;
        raga_go(raga_kept&255);
    }
    if (!ours || used>50) practice_store();   /* (its erase now, before there is sound: raga_keep never needs one) */
}

/* ------------------------------------------------------------------ controls --- */
static const int8_t ENC_PARAM[NE] = {CP_STAGE, CP_TALA, CP_RAGA, CP_KALAM, CP_GAMAKA, CP_SRUTI, CP_VOICE};
static const char *const MEM_NAME[MEM_N] = {"MEM OFF", "MEM 1 KRITI", "MEM 3 KRITIS", "MEM KEEP"};

/* K4's place in the instrument list, before the name, so a favourite is easy to find again. */
static void voice_label(char *out,int len,int shortname)
{
    int v=cm_get(CP_VOICE), n;
    n=voice_pos(v)+1;
    char *p=out;
    if (n>=10) *p++=(char)('0'+n/10);
    *p++=(char)('0'+n%10);
    *p++=' ';
    cm_param_text(CP_VOICE,v,p,len-(int)(p-out));
    if (shortname) {                               /* the first word of a long name */
        while (*p && *p!=' ') ++p;
        *p=0;
    }
}

static void announce(int p, int tone)
{
    char s[48], v[24];
    int i = 0, k = 0;
    const char *name = tone ? cm_tone_name(p) : cm_param(p)->name;
    if (tone)
        cm_tone_text(p, v, sizeof v);
    else if (p==CP_VOICE)
        voice_label(v, sizeof v, 0);
    else
        cm_param_text(p, cm_get(p), v, sizeof v);
    while (name[i] && k < 30)
        s[k++] = name[i++];
    s[k++] = ' ';
    for (i = 0; v[i] && k < 46; i++)
        s[k++] = v[i];
    s[k] = 0;
    ann_later(s, ANN_NOW, 300u, plat_ms());
}

static const int singers[]={VX_SWARA,VX_SWARA_BOY,VX_SWARA_WOMAN,VX_SWARA_GIRL};    /* male, then female */
static const char *const singer_names[]={"MAN","BOY","WOMAN","GIRL"};
static int singer_index;
static uint8_t singer_child[2];                       /* of each pair, the one last chosen */
static void singer_use(int i) { singer_index=i; singer_child[i/2]=(uint8_t)(i&1); }
static int main_begun(const cm_status_t *st)     /* the concert's kriti or pallavi has begun: its tala and kind stay */
{
    return st->form>CF_MAIN || (st->form==CF_MAIN && st->stage!=ST_ALAPANA && st->stage!=ST_TANAM);
}
static int melodic_lesson(int p);
static void lead_set(int v)
{
    int mix=cm_mix(), lesson=melodic_lesson(voice_page);
    cm_set(CP_VOICE,v);
    if (mix<8 && !lesson) cm_mix_set(mix);                     /* the players' preset, as planned for this lead */
}
static int singer_number(int v)
{
    for (int i=0;i<4;i++) if (singers[i]==v) return i;
    return 0;
}
static void raga_number(int id,int x,int y,uint16_t color)
{
    int n=catalog_pos(id)+1;
    char index[]="000/000";
    for (int i=2,total=RAGA_N;i>=0;i--,total/=10,n/=10) {
        index[i]+=n%10;
        index[i+4]+=total%10;
    }
    ui_text(x,y,&FONT_XS,index+(index[0]=='0'),color,1);
}

static const char *const FORM[] = {"", "VARNAM", "BRISK PIECE", "SLOW PIECE", "MAIN PIECE", "LIGHT PIECE", "MANGALAM"};
static int main_rtp(const cm_status_t *st)   /* the main piece is, or will be, a ragam-tanam-pallavi */
{
    return st->form == 4 && (st->stage == ST_PALLAVI || (st->stage != ST_KRITI && st->stage != ST_SWARAM &&
                             cm_get(CP_STAGE) == ST_CONCERT_RTP && comp_rtp(st->raga)));
}

static int play_stage;                     /* what PLAY plays: AUTO, or the part SELECT chose */
static void turn(int p, int32_t d, int tone)         /* (input() passes a real parameter and a nonzero turn) */
{
    if (d > 1000)
        d = 1000;
    if (d < -1000)
        d = -1000;
    if (tone) {
        if (!cm_tone_hi(p))
            return;
        cm_tone_set(p, cm_tone_get(p) + (int)d);
    } else if (p==CP_RAGA) {
        raga_go(catalog[(catalog_pos(cm_get(p))+RAGA_N+d%RAGA_N)%RAGA_N]);
        if (a_own) ui_say("YOUR SETUP",raga_get(cm_get(p))->name);
    } else if (p==CP_STAGE) {              /* AUTO and the single parts, PLAY's; the concerts are on GLO and EDIT */
        play_stage=study_limit(play_stage+(int)d,ST_AUTO,ST_PALLAVI);
        cm_set(p,play_stage);
    } else if (p==CP_VOICE) {
        int v=cm_get(p);
        if (vx_singer(v)) singer_use(singer_number(v));
        v=voice_order[study_limit(voice_pos(v)+d,0,(int)sizeof voice_order-1)];
        if (vx_singer(v)) {
            int pair=singer_number(v)/2;
            singer_use(pair*2+singer_child[pair]);
            v=singers[singer_index];
        }
        if (v!=cm_get(p)) fx_part=PART_LEAD;
        lead_set(v);
    } else if (p==CP_TALA && cm_get(CP_STAGE)>=ST_CONCERT && (ui.playing || ui.paused)) {
        cm_status_t st;
        char v[24];
        cm_status(&st);
        cm_set(p, cm_get(p) + (int)d);
        int coming = !main_begun(&st);
        cm_param_text(p, cm_get(p), v, sizeof v);
        ui_say(v, coming ? "FOR THE MAIN PIECE" : "FOR THE NEXT CONCERT");      /* (a concert keeps the talas of its pieces) */
        ann_say(v, coming ? " FOR THE MAIN PIECE" : " FOR THE NEXT CONCERT", ANN_NOW);
        return;
    } else if (p==CP_KALAM) {
        cm_status_t st;
        int v=cm_get(p);
        cm_status(&st);
        if (st.item || st.closing==2) {    /* the knob stops where the piece's sound does, and turns back from there */
            int form=st.closing==2 ? CF_MANGALAM : st.form, pct=st.closing==2 ? 100 : st.pct, lo=40, hi=120;
            while (comp_pace(lo+1,form,pct)==comp_pace(40,form,pct)) ++lo;
            while (comp_pace(hi-1,form,pct)==comp_pace(120,form,pct)) --hi;
            if (d>0 ? v+d>hi : v+d<lo) {
                char most[24];
                int n=comp_pace(d>0 ? 120 : 40,form,pct), k=0;
                const char *is=d>0 ? " IS ITS FASTEST" : " IS ITS SLOWEST";
                if (n>99) most[k++]=(char)('0'+n/100);
                most[k++]=(char)('0'+n/10%10);
                most[k++]=(char)('0'+n%10);
                while (*is) most[k++]=*is++;
                most[k]=0;
                if (d>0 ? v<hi : v>lo) cm_set(p,d>0 ? hi : lo);
                ui_say(FORM[form],most);
                ann_say("KALAM ",most,ANN_NOW);
                return;
            }
            if (v>hi) v=hi;
            if (v<lo) v=lo;
        }
        cm_set(p,v+(int)d);
    } else
        cm_set(p, cm_get(p) + (int)d);
    announce(p, tone);
}

static void fx_open(void)                 /* there again; a part this lead has not: the lead's own */
{
    if (fx_part==PART_PLAYERS) fx_part=PART_GROUP;     /* (kept by an older version) */
    cm_tone_part(fx_part==PART_DRONE && cm_get(CP_VOICE)==VX_NADASWARAM ? PART_LEAD : fx_part);
    announce(TN_CHAR,1);
}

static void tone_encoder(int r, int32_t d)
{
    if (r >= EN_K1) {
        turn(TN_K1 + r - EN_K1, d, 1);
    } else if (r == EN_PRESET) {
        int n = cm_tone_hi(TN_CHAR) + 1;
        cm_tone_set(TN_CHAR, (cm_tone_get(TN_CHAR) + n + d % n) % n);
        announce(TN_CHAR, 1);
    } else if (r == EN_SELECT) {
        int part = cm_part(), step = d > 0 ? 1 : -1;
        int count = PART_COUNT - 1 - !cm_has_violin() - (cm_get(CP_VOICE) == VX_NADASWARAM);
        for (int n = d % count; n; n -= step) {
            do {
                part = (part + step + PART_COUNT) % PART_COUNT;
            } while (part == PART_PLAYERS || (part == PART_VIOLIN && !cm_has_violin()) ||
                     (part == PART_DRONE && cm_get(CP_VOICE) == VX_NADASWARAM));
        }
        cm_tone_part(fx_part = part);
        announce(TN_CHAR, 1);
    } else if (r==EN_ALGO && cm_part()==PART_LEAD && vx_singer(cm_get(CP_VOICE))) {
        singer_use(singer_number(cm_get(CP_VOICE))^(d&1));     /* man and boy, or woman and girl */
        lead_set(singers[singer_index]);
        ann_say("SINGER ",singer_names[singer_index],ANN_NOW);
    } else if (r == EN_ALGO && cm_has_violin() && cm_part() <= PART_VIOLIN) {
        char msg[24] = "VIOLIN LEVEL ";
        cm_set_violin_level(cm_violin_level() + (d > 100 ? 100 : d < -100 ? -100 : (int)d));
        cm_param_text(CP_LEAD, cm_violin_level(), msg + 13, sizeof msg - 13);
        ann_later(msg, ANN_NOW, 300u, plat_ms());
    }
}

#include "practice_controls.h"

#include "../dsp/studio.h"
static uint8_t overrides[CM_REC+COURSE_COUNT]; /* zero follows the selected singer */

static int lesson_voice(void) { int v=cm_get(CP_VOICE); return vx_singer(v)?0:v+1; }
static int melodic_lesson(int p)
{
    return p==CM_LFO ||
           (p>=CM_REC && p!=CM_REC+RHYTHM && p!=CM_REC+KORVAI && p!=CM_REC+PROGRESS);
}

static int concert_lead(void)
{
    return melodic_lesson(voice_page)?concert_voice:cm_get(CP_VOICE);
}

static void visit_page(int target)
{
    int v=cm_get(CP_VOICE);
    if (melodic_lesson(voice_page)) overrides[voice_page]=(uint8_t)lesson_voice();
    else concert_voice=v;
    voice_page=target;
    int lead=overrides[target]?overrides[target]-1:singers[singer_index];
    cm_visit_voice(target,melodic_lesson(target)?lead:concert_voice);
}

static void school_open(void);
static int view_raga(void);
#include "studio_controls.h"
static int guide_page, school_seen, school_raga;

static void forget_views(void)
{
    voice_page=CM_CONCERT;
    studio.page=studio_return=0;
    for (int i=0;i<COURSE_COUNT;i++) courses_saved[i].page=0;
    study.active=school_seen=0;
    guide_page=0;
    ui.page=PAGE_MAIN;
    layers=0;
    cm_tone_part(PART_LEAD);
}

/* The lesson book (Sarali, Janta, Dhatu), from the SEQ list. */
static void school_open(void)
{
    if (studio.page) studio_leave();
    studio_return=1;
    visit_page(CM_LFO);
    study.active=1;
    if (!school_seen || school_raga!=study_id()) study_start();
    school_seen=1;
    school_raga=study_id();
}

/* The transport. PLAY starts play_stage, pauses it and goes on; GLO and EDIT start their concerts. Every start is other
 * music. A press of the lit concert's button, or PLAY held, ends it: the mangalam; another: silence. */
static uint32_t play_held;                 /* when PLAY went down over music, 0: it did not */
static void music_begin(int stage)
{
    cm_set(CP_STAGE,stage);
    cm_seed(plat_ms());
    cm_play(1);
    ui.playing=1;
    ui.paused=0;
    ann_say(stage==ST_CONCERT?"CONCERT":stage==ST_CONCERT_RTP?"CONCERT RTP":"PLAYING",0,ANN_NOW);
}
static void music_off(void)                /* (stopped: the screen names what PLAY plays) */
{
    ui.playing=ui.paused=0;
    cm_set(CP_STAGE,play_stage);
    ann_say("STOPPED",0,ANN_NOW);
}
static void music_pause(int on)
{
    cm_pause(on);
    ui.paused=(uint8_t)on;
    ui.playing=(uint8_t)!on;
}
static void music_end(void)
{
    cm_status_t st;
    int stage=cm_get(CP_STAGE);
    cm_status(&st);
    if (ui.paused) music_pause(0);
    if (st.closing || (stage!=ST_AUTO && stage<ST_CONCERT)) { cm_play(0); music_off(); return; }
    cm_close();
    ann_say("MANGALAM",0,ANN_NOW);
}
static void concert_button(int stage)
{
    cm_status_t st;
    int now=cm_get(CP_STAGE), on=ui.playing || ui.paused;
    cm_status(&st);
    if (on && now==stage) music_end();
    else if (on && now>=ST_CONCERT && !st.closing) {      /* the other kind: the same concert goes on, its main piece changes */
        if (ui.paused) music_pause(0);
        cm_set(CP_STAGE,stage);
        if (main_begun(&st)) ui_say(stage==ST_CONCERT?"CONCERT":"CONCERT RTP","FROM THE NEXT ONE");   /* (its main piece is chosen) */
        ann_say(stage==ST_CONCERT?"CONCERT":"CONCERT RTP",0,ANN_NOW);
    } else music_begin(stage);
}

/* Navigation never sends a fresh lesson command to a visited page.
 * SCL (the scale and the levels, then the raga's guide) sits over the current activity without stopping its clock. */
static int navigate(uint32_t down)
{
    if (down&(1u<<B_HOME)) {
        if (ui.paused) { ui.playing=1; ui.paused=0; }
        if (melodic_lesson(voice_page)) {
            overrides[voice_page]=(uint8_t)lesson_voice();
            cm_set(CP_VOICE,concert_voice);
        }
        places_take();
        if (studio.page==2 && studio.mode==RHYTHM) studio.bpm=lesson_bpm;
        forget_views();
        pr_switch(0);
        cm_home();
        cm_seed(plat_ms());
        return 1;
    }
    int rec=!!(down&(1u<<B_SEQ)), layer=!!(down&((1u<<B_ENV)|(1u<<B_LFO))), play=!!(down&(1u<<B_PLAY)),
        concert=down&(1u<<B_GLO)?ST_CONCERT:down&(1u<<B_EDIT)?ST_CONCERT_RTP:0;
    if (concert) down=0, rec=layer=play=0;
    if (study.active && ui.page==PAGE_MAIN) down&=~(1u<<B_SEL);       /* SCL picks the practice part there */
    if (!layers && (down&((1u<<B_SEL)|(1u<<B_FX)))) {
        int scl=!!(down&(1u<<B_SEL));
        ui.page=scl?(ui.page==PAGE_SCALE?PAGE_NOTES:ui.page==PAGE_NOTES?PAGE_MAIN:PAGE_SCALE):ui.page==PAGE_TONE?PAGE_MAIN:PAGE_TONE;

        cm_tone_part(PART_LEAD);
        if (ui.page==PAGE_TONE) fx_open();
        else ann_say(ui.page==PAGE_NOTES?"RAGA GUIDE":ui.page==PAGE_SCALE?"SCALE":"BACK",0,ANN_NOW);
        return 1;
    }
    if (ui.page!=PAGE_MAIN && rec && (studio.page || study.active)) {
        ui.page=PAGE_MAIN;
        cm_hold(0);
        cm_tone_part(PART_LEAD);
        return 1;
    }
    if (ui.page!=PAGE_MAIN && play) {     /* over a silent concert: PLAY starts it and the page stays */
        if (!studio.page && !study.active && !ui.playing) return 0;
        ui.page=PAGE_MAIN;
        cm_hold(0);
        cm_tone_part(PART_LEAD);
        return 1;
    }
    if (!(concert || rec || layer || (play && ((study.active && !cm_book_done()) || (studio.page==2 && studio.mode<PROGRESS && !quiz(studio.mode)))))) return 0;
    ui.page=PAGE_MAIN;
    cm_hold(0);
    if (rec && studio.page) return studio_input(down,0);
    if (studio.page) studio_leave();
    if (study.active && !rec) studio_return=IN_SCHOOL;
    study.active=0;
    if (layer) {
        visit_page(CM_MENU);
        practice_input(down);
        if (!layers) visit_page(CM_CONCERT);
        return 1;
    }
    if (layers) { layers=0; pr_switch(0); }
    cm_tone_part(PART_LEAD);
    if (concert) {
        visit_page(CM_CONCERT);
        concert_button(concert);
    } else if (play) {
        visit_page(CM_CONCERT);
        if (ui.paused) music_pause(0);
        else if (!ui.playing) music_begin(play_stage);
    } else if (studio_return==IN_SCHOOL) school_open();
    else {
        if (studio_return==2) studio_enter();
        else { studio.page=1; visit_page(CM_MENU); }
        ann_say(courses[studio.mode],0,ANN_NOW);
    }
    return 1;
}

/* To the ragas of another letter, on or back. */
static void letter_go(int d)
{
    int n=(int)(sizeof families/sizeof *families), j=n-1;
    while (families[j].first>catalog_pos(cm_get(CP_RAGA))) --j;
    j=(j+n+d%n)%n;
    raga_go(catalog[families[j].first]);
    ui_say(families[j].name,raga_get(catalog[families[j].first])->name);
    announce(CP_RAGA,0);
}

static void input(void)
{
    uint32_t b = plat_buttons(), down = b & ~ui.btn_prev, k = plat_keys(), kdn = k & ~ui.keys_prev,
             kup = ~k & ui.keys_prev, i;
    int r;
    ui.btn_prev = b;
    ui.keys_prev = k;
    for (i = 0; i < NKEYS; i++)           /* a key let go always counts, whatever button goes down with it */
        if (kup & (1u << i)) {
            if (ui.semi[i] > -100) cm_swara(ui.semi[i], 0);
            ui.semi[i] = -100;
        }
    static unsigned previous;
    unsigned event=cm_advance();
    if (previous!=event) {
        previous=event;
        int set=(event>>8)&255;
        if (studio.page==2 && !quiz(studio.mode) && (studio.mode<PROGRESS || studio.mode==ECHO) &&
            set<drill_sets(studio.mode) && (int)(event&255)<drill_rows(studio.mode,set)) {
            studio.set=set;
            studio.row=event&255;
            studio.saved=0;
            if (studio.mode==ECHO) studio.guess=studio.result=0;
        }
    }
    if (play_held && (down || !(b & (1u << B_PLAY)))) {     /* let go: pause, or go on */
        play_held = 0;
        if (ui.playing || ui.paused) {
            music_pause(!ui.paused);
            ann_say(ui.paused ? "PAUSED" : "PLAYING", 0, ANN_NOW);
        }
    } else if (play_held && (int32_t)(plat_ms() - play_held) >= 700)   /* (signed: | 1u may be a ms ahead) */
       {
        play_held = 0;
        if (ui.playing || ui.paused) music_end();
    }
    if (navigate(down)) return;
    if (ui.page==PAGE_MAIN && studio_input(down,kdn)) return;
    if (down & (1u << B_SAVE)) {
        char v[24];
        cm_param_text(CP_RAGA, cm_get(CP_RAGA), v, sizeof v);
        if (settings_save() == 0) {
            ui_say(layers ? "PRACTICE SAVED" : "SAVED", v);   /* (and the raga's setup: the drone's sound is in it) */
            ann_say(layers ? "PRACTICE SAVED " : "SAVED ", v, ANN_NOW);
        } else {
            ui_say("NOT SAVED", "FLASH ERROR");
            ann_say("NOT SAVED FLASH ERROR", 0, ANN_NOW);
        }
    }
    if (practice_input(down)) return;
    if (ui.page==PAGE_MAIN && study.active) {
        study_input(down);
        school_raga=study_id();
        return;
    }
    {
        cm_status_t st;
        cm_status(&st);
        if (st.ends != ui.ends) {         /* v13: the mangalam sung, the concert stopped by itself */
            ui.ends = st.ends;
            if (ui.playing) music_off();
        }
        if (down & (1u << B_PLAY)) {
            if (!ui.playing && !ui.paused) music_begin(play_stage);
            else if (st.closing) music_end();
            else play_held = plat_ms() | 1u;
        }
    }
    if (down & (1u << B_OCTDN) && ui.octave > -1)
        ui.octave--;
    if (down & (1u << B_OCTUP) && ui.octave < 1)
        ui.octave++;
    if (ui.page == PAGE_MAIN && down & (1u << B_OCTDN | 1u << B_OCTUP)) {
        const char *at = ui.octave < 0 ? "LOW" : ui.octave ? "HIGH" : "MIDDLE";
        ui_say("KEYS OCTAVE", at);
        ann_say("KEYS OCTAVE ", at, ANN_NOW);
    }
    for (r = 0; r < NE; r++) {
        int32_t d = plat_enc(r);
        if (!d)
            continue;
        if (ui.page == PAGE_TONE)
            tone_encoder(r, d);
        else if (r == EN_SELECT && ui.btn_prev & (1u << B_SEL)) {   /* SCL held: how long the player's line is kept */
            cm_memory(study_limit(cm_memory_get()+study_limit(d,-MEM_N,MEM_N),0,MEM_N-1));
            ui_say("YOUR LINE",MEM_NAME[cm_memory_get()]+4);
            ann_say("MEMORY ",MEM_NAME[cm_memory_get()]+4,ANN_NOW);
        } else if (r == EN_PRESET && ui.btn_prev & (1u << B_SEL) && !studio.page && !study.active)
            letter_go(study_limit(d,-100,100));                     /* (and PRESETS: by letter) */
        else if (ui.page == PAGE_NOTES && r==EN_SELECT)
            guide_page=study_limit(guide_page+study_limit(d,-7,7),0,RAGA_NPRAY+1);
        else if (r==EN_PRESET && (study.active || lesson_raga())) {
            if (study.active) {
                study_raga(d);
                study_start();
                school_raga=study_id();
            } else if (studio.mode>=ECHO) {
                coach_input(0,0,0,study_limit(d,-100,100),0,0,0,0);
            } else {
                studio.id=studio_raga(studio.mode,studio.id,study_limit(d,-100,100));
                raga_own();
                if (studio.mode==GEETHAM) studio.row=0;
                if (studio.mode==EAR) studio.choices[0]=studio.id;
                studio_play();
            }
        } else if (ui.page != PAGE_MAIN && r != EN_PRESET)
            continue;                      /* SCL's pages are for reading: only the raga turns */
        else
            turn(ENC_PARAM[r], d, 0);
    }
    for (i = 0; i < NKEYS; i++) {        /* keymap.h: white keys the raga's swaras, black keys its phrases */
        if (kdn & (1u << i)) {
            if (ui.paused && !study.active) {   /* (the sound stands still: nothing would be heard) */
                ui_say("PAUSED", "PLAY GOES ON");
                ann_say("PAUSED", 0, ANN_NOW);
                continue;
            }
            const raga_t *g = raga_get(study.active ? study_id() : cm_now(CP_RAGA));
            int L = key_swara((int)i, ui.octave, g);
            ui.semi[i] = (int8_t)(L < -100 ? -100 : L);
            if (L > -100)
                cm_swara(L, 1);
            else if (-100 - L <= RAGA_NPRAY + 1) {
                char a[] = "PHRASE 1";
                int j = -100 - L;
                a[7] = (char)('1' + j);
                cm_phrase(j);
                ui_say(j < RAGA_NPRAY ? a : j == RAGA_NPRAY ? "AROHANA" : "AVAROHANA",
                       j < RAGA_NPRAY ? g->prayoga[j] : j == RAGA_NPRAY ? g->aro : g->ava);
            }
        }
    }
    {                                     /* the lead has taken the player's line */
        static uint8_t line;
        cm_status_t st;
        cm_status(&st);
        if (st.line != line)
            ui_say("YOUR LINE", cm_get(CP_STAGE) == ST_AUTO ? "FOR THE NEXT KRITI" : cm_get(CP_STAGE) >= ST_CONCERT ? "KEPT FOR THE CONCERT" :
                   "THE LEAD SINGS IT");
        line = st.line;
        static uint8_t at;                /* the concert's next item */
        if (st.item && st.item != at) {
            const char *name = raga_get(st.raga)->name;
            for (int j = 0; st.form == 1 && j < PIECES; j++)
                if (pieces[j].varnam && pieces[j].id == st.raga) name = pieces[j].name;
            const char *form = main_rtp(&st) ? "RAGAM TANAM PALLAVI" : FORM[st.form];
            ui_say(form, name);
            ann_say(form, name, ANN_NOW);
        }
        at = st.item;
        static uint8_t back;
        if (st.back != back) ui_say("YOUR LINE", "COMES BACK");
        back = st.back;
    }
}

void ui_say(const char *a, const char *b)
{
    int i;
    for (i = 0; a && a[i] && i < 23; i++)
        ui.say_a[i] = a[i];
    ui.say_a[i] = 0;
    for (i = 0; b && b[i] && i < (int)sizeof ui.say_b - 1; i++)
        ui.say_b[i] = b[i];
    ui.say_b[i] = 0;
    ui.say_t = plat_ms() | 1u;
}

/* ------------------------------------------------------------------ screen --- */
static const felucca_font_t *fit(const char *s, int w)   /* the biggest font the text fits in */
{
    if (text_w(&FONT_L, s) <= w)
        return &FONT_L;
    return text_w(&FONT_M, s) <= w ? &FONT_M : &FONT_S;
}

static int swara_short(const raga_t *g, int L, char *o)   /* "S", "R2", "G3" ... (its letter, its variant) */
{
    const char *n = raga_swara_name(g, L);
    int k = 0, i;
    o[k++] = n[0];
    for (i = 1; n[i]; i++)
        if (n[i] >= '0' && n[i] <= '9')
            o[k++] = n[i];
    o[k] = 0;
    return k;
}

static void scale_line(const raga_t *g, int down, char *t)   /* arohana (or avarohana) as the raga sings it, vakra
                                                              * turns and all: "S G3 R2 G3 M1 P D2 P S'" */
{
    int8_t L[2 * RAGA_MAXN + 4];
    int i, k = 0, n = raga_scale(g, down, L, (int)sizeof L);
    for (i = 0; i < n; i++) {
        if (i)
            t[k++] = ' ';
        if (raga_variant(g,i?L[i-1]:RAGA_NONE,L[i],i+1<n?L[i+1]:RAGA_NONE)) {
            const char *alt=raga_anya_name(g,L[i]);
            t[k++]=*alt;
            while (*alt) { if (*alt>='1' && *alt<='3') t[k++]=*alt; ++alt; }
        } else k += swara_short(g, L[i], t + k);
        if (L[i]<0) t[k++]=',';
        if (L[i] >= g->n)
            t[k++] = '\'';
    }
    t[k] = 0;
}

static void beat_dots(int cx, int y, int tala, int now, int on)   /* the tala's aksharas by anga; beats big, fingers small */
{
    const tala_t *t = tala_get(tala);
    int a, g = 0, in = 0, w = 0, x, step = t->aksharas > 12 ? 12 : 14;   /* (16 counts: a little closer) */
    for (a = 0; a < t->aksharas; a++)
        w += step;
    w += 8 * (t->nangas - 1);
    x = cx - w / 2;
    for (a = 0; a < t->aksharas; a++) {
        int k = t->kriya[a], sz = k == K_FINGER ? 5 : 9, lit = on && a == now;
        uint16_t c = lit ? RGB(232,150,60) : k == K_WAVE ? RGB(110,92,76) : RGB(244,226,196);
        if (lit)
            sz += 2;
        cv_rect(x + (step - sz) / 2, y + (11 - sz) / 2, sz, sz, c);
        if (k == K_WAVE && !lit)          /* (a wave of the hand: hollow) */
            cv_rect(x + (step - sz) / 2 + 2, y + (11 - sz) / 2 + 2, sz - 4, sz - 4, RGB(18,14,12));
        x += step;
        if (++in == t->anga[g] && g + 1 < t->nangas)
            x += 8, g++, in = 0;
    }
}

/* Two 120-pixel bands, the same order as the physical controls. */
static void tone_screen(void)
{
    char v[24];
    int pair = cm_has_violin() && cm_part() <= PART_VIOLIN;
    uint16_t panel = RGB(107, 17, 60), label = RGB(255, 230, 135);
    cv_begin(240, 120, bg_col);
    {                                      /* the stage's four knobs, to read: they are turned on the stage */
        static const char *const before[] = {"KAL ", "  GAM ", "  ", "  "};
        char now[64];
        int n = 0;
        for (int i = 0; i < 4; i++) {
            int p = ENC_PARAM[EN_K1 + i];
            for (const char *c = before[i]; *c; c++) now[n++] = *c;
            cm_param_text(p, cm_now(p), v, sizeof v);
            for (int j = 0; v[j] && n < 63; j++) now[n++] = v[j];
        }
        now[n] = 0;
        while (text_w(&FONT_XS, now) > 180 && n > 24) now[--n] = 0;       /* (a long instrument name: its start) */
        ui_text(5, 3, &FONT_XS, now, fg_col, 0);
        ui_text(230 - text_w(&FONT_XS, "FX BACK") / 2 + 4, 3, &FONT_XS, "FX BACK", label, 1);
    }
    if (pair) {
        ui_text(10, 30, &FONT_B, "SELECT", label, 0);
        voice_label(v, sizeof v, 0);
        const felucca_font_t *font = text_w(&FONT_B,v)>70?&FONT_XS:&FONT_B;
        int wide = text_w(font,v)+8>74 ? text_w(font,v)+8 : 74;           /* (16 VOCAL FEMALE) */
        if (cm_part() == PART_VIOLIN) cv_rect(157, 24, 74, 26, acc_col);
        else cv_rect(116-wide/2, 24, wide, 26, acc_col);
        ui_text(116, 29, font, v, cm_part() == PART_VIOLIN ? fg_col : bg_col, 1);
        ui_text(194, 29, &FONT_B, "VIOLIN", cm_part() == PART_VIOLIN ? bg_col : fg_col, 1);
    } else {
        ui_text(10, 30, &FONT_B, "SELECT", label, 0);
        const char *name = cm_tone_name(TN_CHAR);
        ui_text(87, 28, &FONT_S, "<", acc_col, 1);
        ui_text(155, 25, text_w(&FONT_M,name)>115 ? &FONT_B : &FONT_M, name, fg_col, 1);
        ui_text(224, 28, &FONT_S, ">", acc_col, 1);
    }
    ui_text(10, 61, &FONT_B, "PRESETS", label, 0);
    cm_tone_text(TN_CHAR, v, sizeof v);
    ui_text(155, 54, text_w(&FONT_M,v)<=110 ? &FONT_M : text_w(&FONT_B,v)<=124 ? &FONT_B : &FONT_XS, v, fg_col, 1);
    ui_text(87, 57, &FONT_S, "<", acc_col, 1);
    ui_text(224, 57, &FONT_S, ">", acc_col, 1);
    for (int i = 0; i <= cm_tone_hi(TN_CHAR); i++)
        cv_rect(150 - cm_tone_hi(TN_CHAR)*7 + i * 14, 81, 11, 3, i == cm_tone_get(TN_CHAR) ? acc_col : dim_col);
    if (cm_part()==PART_LEAD && vx_singer(cm_get(CP_VOICE))) {
        ui_text(10,94,&FONT_B,"ALGO  SINGER",label,0);
        for (int i=0,now=singer_number(cm_get(CP_VOICE));i<2;i++) {     /* the two of this lead, the present one lit */
            int one=(now&~1)+i, x=i?207:145;
            if (one==now) cv_rect(x-29,90,58,20,acc_col);
            ui_text(x,93,&FONT_B,singer_names[one],one==now?bg_col:fg_col,1);
        }
    } else if (pair) {
        ui_text(10, 94, &FONT_XS, "ALGORITHM", label, 0);
        ui_text(129, 94, &FONT_XS, "VIOLIN LEVEL", fg_col, 1);
        cm_param_text(CP_LEAD, cm_violin_level(), v, sizeof v);
        ui_text(208, 94, &FONT_B, cm_violin_level() ? v : "MUTE", acc_col, 1);
    } else
        ui_text(120, 94, &FONT_XS, cm_part() == PART_FX && !cm_tone_get(TN_CHAR) ? "BYPASS   /   TURN PRESETS" :
            cm_part() == PART_GROUP ? cm_who() :
            cm_part() == PART_DRONE ? "CHANGES ON NEXT PLUCK" : "SELECT PART  /  PRESETS SOUND", label, 1);
    cv_blit(0, 0);
    cv_begin(240, 120, bg_col);
    for (int i = 0; i < 4; i++) {
        int y = i * 30, value = cm_tone_get(TN_K1 + i);
        char number[] = "1";
        number[0] += i;
        cv_rect(9, y + 4, 20, 21, panel);
        ui_text(19, y + 6, &FONT_B, number, acc_col, 1);
        const char *name = cm_tone_name(TN_K1 + i);
        ui_text(36, y + 6, text_w(&FONT_B, name) <= 62 ? &FONT_B : &FONT_XS, name, fg_col, 0);
        cv_rect(101, y + 12, 92, 5, panel);
        if (value)
            cv_rect(101, y + 12, (value * 92 + 99) / 100, 5, acc_col);
        cv_rect(146, y + 10, 1, 9, label);
        cm_tone_text(TN_K1 + i, v, sizeof v);
        ui_text(216, y + 6, &FONT_B, v, fg_col, 1);
    }
}

static char *pr_number(char *,int);
#include "kutcheri.h"

/* The battery, top right. Its divider halves the cell and full scale is 3.3 V, so raw = volts x 155: worked out from
 * SLOOP's levels (591, 561, 531), not measured. The curve is a usual lithium cell's: right to a tenth or so, and high
 * while a cable charges it (mint). */
static int battery_percent(int raw)        /* to the nearest 5 */
{
    static const struct { int16_t raw; uint8_t pct; } curve[]={{512,0},{535,5},{571,10},{580,20},{584,30},{588,40},{592,50},
        {600,60},{608,70},{617,80},{629,90},{643,100}};
    int i=1, n=(int)(sizeof curve/sizeof *curve);
    if (raw<=curve[0].raw) return 0;
    if (raw>=curve[n-1].raw) return 100;
    while (raw>curve[i].raw) ++i;
    int a=curve[i-1].pct, p=a+(curve[i].pct-a)*(raw-curve[i-1].raw)/(curve[i].raw-curve[i-1].raw);
    return (p+2)/5*5;
}
static void battery(void)
{
    static int shown=-1, last;
    char s[]="100%", *p=s;
    int raw=plat_battery();
    if (raw<0) return;
    if (shown<0 || raw-last>1 || last-raw>1) shown=battery_percent(last=raw);   /* (a count of noise does not move it) */
    uint16_t c=plat_usb_power()?mint:shown<=10?coral:silk;
    if (shown<100) {
        p=s+(shown<10?2:1);
        s[1]=(char)('0'+shown/10);
        s[2]=(char)('0'+shown%10);
    }
    ui_text(226,2,&FONT_XS,p,c,1);
    cv_rect(198,5,12,8,c);
    cv_rect(210,7,1,4,c);
    cv_rect(199,6,10,6,ink);
    cv_rect(200,7,(shown*8+50)/100,4,c);
}
static void message_box(int y0)
{
    if (ui.say_t) {                       /* the message box, 1.5 s */
        if ((int32_t)(plat_ms() - ui.say_t) < 1500) {
            cv_rect(20, y0, 200, 52, RGB(40, 30, 24));
            ui_text(120, y0+6, &FONT_S, ui.say_a, fg_col, 1);
            ui_text(120, y0+26, text_w(&FONT_S, ui.say_b) > 196 ? &FONT_XS : &FONT_S, ui.say_b, acc_col, 1);
        } else {
            ui.say_t = 0;
        }
    }
}


static void study_hand(int,int,uint16_t);
#include "practice_ui.h"
#include "school_ui.h"
#include "raga_notes.h"
static void guide_line(int y,const char *s,uint16_t color)
{
    ui_text(120,y,text_w(&FONT_S,s)>234?&FONT_XS:&FONT_S,s,color,1);
}
static void guide_notes(const raga_t *g,int resting,int y)
{
    char text[40];
    int pos=0;
    for (int i=0;i<g->n;i++) {
        if (!(resting?raga_is_nyasa(g,i):raga_is_jiva(g,i))) continue;
        if (pos) text[pos++]=' ';
        const char *s=raga_swara_name(g,i);
        while (*s && pos<37) text[pos++]=*s++;
    }
    text[pos]=0;
    guide_line(y,pos?text:"FOLLOW THE PHRASE",ivory);
}

static int view_raga(void)
{
    if (study.active) return study_id();
    if (lesson_raga()) return studio.mode==COMPARE && studio.tune && !studio.result?cm_get(CP_RAGA):studio.id;   /* (its quiz: no telling) */
    return studio.page?cm_get(CP_RAGA):cm_now(CP_RAGA);
}
static void guide_draw(const raga_t *g)
{
    const struct listening *n=&guide[view_raga()];
    cv_begin(240,120,ink);
    cv_rect(0,0,240,32,plum);
    raga_number(view_raga(),21,8,mint);
    ui_text(120,6,text_w(&FONT_S,g->name)>148?&FONT_XS:&FONT_S,g->name,silk,1);
    ui_text(120,36,&FONT_XS,g->kind,sandal,1);
    ui_text(120,56,&FONT_XS,"IMAGINE",mint,1);
    guide_line(71,n->mood,ivory);
    ui_text(120,96,&FONT_XS,*n->time?"TRADITIONAL TIME":"LISTEN FOR",sandal,1);
    cv_blit(0,0);
    cv_begin(240,120,ink);
    guide_line(0,*n->time?n->time:raga_vakra(g)?"THE CHANGE ON RETURN":g->n==5?"FIVE NOTE LEAPS":g->n==6?"SIX NOTE SHAPE":"SEVEN NOTE COLOUR",gold);
    if (guide_page>RAGA_NPRAY) {
        ui_text(120,24,&FONT_XS,"DWELL ON",mint,1);
        guide_notes(g,0,37);
        ui_text(120,60,&FONT_XS,"REST ON",mint,1);
        guide_notes(g,1,73);
    } else if (guide_page) {
        char label[]="PHRASE 1   BLACK KEY 1 PLAYS IT";       /* (the keys play the concert's raga) */
        label[7]+=guide_page-1;
        label[21]=label[7];
        if (studio.page) label[8]=0;
        ui_text(120,29,&FONT_XS,label,mint,1);
        int id=view_raga();
        const char *fact=id==0?"CREDITED TO RAMASWAMI DIKSHITAR":
            id==12?"BEGINNER SCALE OF PURANDARADASA":
            id==8 || id==39 || id==51 || id==96?"TYAGARAJA PANCHARATNA RAGA":
            id==70?"TRY SEQ FOR FOUR GEETHAMS":
            id==14?"OFTEN CLOSES A CONCERT":0;
        if (fact) ui_text(120,84,&FONT_XS,fact,sandal,1);
        cv_rect(0,48,240,34,ivory);
        guide_line(55,g->prayoga[guide_page-1],ink);
    } else {
        ui_text(120,24,&FONT_XS,"CONCERT",mint,1);
        guide_line(37,n->song,ivory);
        ui_text(120,60,&FONT_XS,*n->film?"FILM CUE":"PHRASE",mint,1);
        guide_line(73,*n->film?n->film:g->prayoga[0],ivory);
    }
    ui_text(120,105,&FONT_XS,"PRESETS RAGA   SELECT MORE   SCL EXIT",gold,1);
    message_box(30);
    cv_blit(0,120);
}

#include "reset_ui.h"
#include "studio_ui.h"
static void draw(void)
{
    if (ui.page==PAGE_MAIN && studio.page) { studio_draw(); return; }
    if (ui.page==PAGE_MAIN && study.active) { study_draw(); return; }
    if (layers) {
        practice_draw();
        return;
    }
    cm_status_t st;
    const raga_t *g = raga_get(view_raga());
    char v[24], t[64];
    int k;
    if (ui.page==PAGE_NOTES) { guide_draw(g); return; }
    int concert = ui.page == PAGE_MAIN;
    if (ui.page == PAGE_TONE) {
        tone_screen();
        goto message;
    }
    cm_status(&st);
    if (concert) {
        cv_begin(240,19,ink);
        int title=cm_get(CP_RAGA);   /* the raga chosen, whatever the concert is playing now */
        cm_param_text(CP_RAGA,title,v,sizeof v);
        ui_text(120,1,text_w(&FONT_B,v)>139?&FONT_XS:&FONT_B,v,silk,1);
        raga_number(title,21,2,mint);
        if (anchored(title)) {             /* a tick: this raga has your setup; coral: changed since SAVE */
            uint16_t c=anchor_changed(title)?coral:gold;
            for (int i=0;i<8;i++) cv_rect(40+i,i<3?8+i:12-i,1,2,c);
        }
        battery();
        cv_blit(0,0);
        kutcheri(&st,g);
        message_box(68);
        cv_blit(0,19);
        cv_begin(240,27,ink);
    } else {
        /* top band: the raga: its name, its kind, arohana and avarohana */
        cv_begin(240, 120, bg_col);
        cv_rect(0,0,240,17,plum);
        raga_number(view_raga(),21,2,mint);
        ui_text(120, 2, &FONT_XS, "SCL RAGA GUIDE", acc_col, 1);
        ui_text(200, 2, &FONT_XS, MEM_NAME[cm_memory_get()], silk, 1);   /* (SCL held, SELECT turned) */
        cm_param_text(CP_RAGA, view_raga(), v, sizeof v);
        ui_text(120, 20, fit(v, 232), v, fg_col, 1);
        ui_text(120, 56, &FONT_XS, g->kind, dim_col, 1);
        scale_line(g, 0, t);                  /* (a vakra scale is longer: the smaller font when it must) */
        ui_text(120, 76, text_w(&FONT_S, t) <= 236 ? &FONT_S : &FONT_XS, t, fg_col, 1);
        scale_line(g, 1, t);
        ui_text(120, 97, text_w(&FONT_S, t) <= 236 ? &FONT_S : &FONT_XS, t, dim_col, 1);
        cv_blit(0, 0);
        /* bottom band: the tala and its beat, the tanpura's strings, the swara now, the settings */
        cv_begin(240, 120, bg_col);
        cm_param_text(CP_TALA, cm_now(CP_TALA), v, sizeof v);
        ui_text(120, 0, &FONT_XS, v, fg_col, 1);
        beat_dots(120, 17, cm_now(CP_TALA), st.akshara, st.aksharas != 0);
        cv_rect(0,77,240,43,plum);

        if (!ui.playing) ui_text(39,0,&FONT_XS,ui.paused?"RESUME":"PRESS PLAY",gold,1);
        if (st.swara>=0) {
            int l=st.octave*g->n+st.swara;
            ui_text(214,0,&FONT_XS,st.anya?raga_anya_name(g,l):raga_swara_name(g,l),mint,1);
        }
    }
    {
        int i, j;
        k = 0;
        {
            const int ps[3] = {CP_SRUTI, CP_VOICE, CP_STAGE};
            for (i = 0; i < 3; i++) {
                const char *sep = i ? " / " : "SA ";
                for (j = 0; sep[j]; j++)
                    t[k++] = sep[j];
                if (ps[i]==CP_VOICE) voice_label(v, sizeof v, 0);
                else cm_param_text(ps[i], cm_get(ps[i]), v, sizeof v);
                for (j = 0; v[j] && k < 46; j++)
                    t[k++] = v[j];
            }
            t[k] = 0;
        }
        const char *section = "", *mode = cm_get(CP_STAGE) == ST_CONCERT_RTP ? "RTP " : "CONCERT ";
        int named = 0;                            /* t: the concert's kind, its piece, the raga sounding */
        if (ui.playing) {
            static const char *const NOW[ST_NSTAGES] = {"", "ALAPANA", "TANAM", "KRITI", "SWARAM", "PALLAVI", "", ""};
            static const char *const SOLO[12] = {"", "TANI", "MOHARA", "KORVAI", "GHATAM", "KANJIRA", "KORAIPPU", "TISRA",
                                                 "NIRAVAL", "TRIKALAM", "SWARAM", "MANGALAM"};
            section = st.solo && st.solo < 12 ? SOLO[st.solo] :
                                  st.stage < ST_NSTAGES ? NOW[st.stage] : "";
            /* Swaram can also be the current solo in a selected Swaram. */
            if (st.solo == 5 && cm_morsing()) section = "MORSING";
            if (concert && cm_get(CP_STAGE) != ST_AUTO && cm_get(CP_STAGE) < ST_CONCERT && (!st.solo || (st.solo == 10 && cm_get(CP_STAGE) == ST_SWARAM)))
                section = "";
            int close = st.closing == 2 && cm_get(CP_STAGE) >= ST_CONCERT;   /* (stopped: the mangalam) */
            if (close || (st.item && (st.form == 1 || st.form == 6))) section = "";
            if (concert && (st.item || close)) {             /* the concert's piece and the raga sounding (the title: the raga chosen) */
                static const char *const KIND[] = {"", "VARNAM", "BRISK", "SLOW", "MAIN", "LIGHT", "MANGALAM"};
                const char *w[] = {mode, KIND[close ? 6 : st.form], " / ", raga_get(cm_now(CP_RAGA))->name};
                for (i = k = 0; i < 4; i++)
                    for (j = 0; w[i][j] && k < 60; j++)
                        t[k++] = w[i][j];
                t[k] = 0;
                named = 1;
            }
        }
        if (concert) {                            /* what is playing: the stage or the piece, the part, the tala */
            char tala[24], stage[24];
            const char *left = t;
            cm_param_text(CP_TALA, cm_now(CP_TALA), tala, sizeof tala);
            cm_param_text(CP_STAGE, cm_get(CP_STAGE), stage, sizeof stage);
            int room = 236 - text_w(&FONT_XS, tala) - 10;
            if (!named) left = stage;
            else if (text_w(&FONT_XS, t) + (*section ? 10 + text_w(&FONT_XS, section) : 0) > room) {   /* (too long: the piece's kind goes, the raga stays) */
                const char *raga = raga_get(cm_now(CP_RAGA))->name;
                for (i = 0; mode[i]; i++) ;
                for (j = 0; raga[j] && i < 60; j++) t[i++] = raga[j];
                t[i] = 0;
            }
            if (*section && text_w(&FONT_XS, left) + 10 + text_w(&FONT_XS, section) > room) section = "";
            int extra = *section ? 10 + text_w(&FONT_XS, section) : 0;
            int x = (240 - text_w(&FONT_XS, left) - extra - 10 - text_w(&FONT_XS, tala)) / 2;
            int which = cm_get(CP_STAGE);             /* the mode in its stage's colour, then what it is playing */
            uint16_t tint = which == ST_CONCERT ? RGB(74,232,140) : which == ST_CONCERT_RTP ? RGB(206,150,255) : gold;
            if (named) {
                ui_text(x, 0, &FONT_XS, mode, tint, 0);
                for (i = 0; mode[i]; i++) ;
                ui_text(x + text_w(&FONT_XS, mode), 0, &FONT_XS, left + i, RGB(244,226,196), 0);
            } else
                ui_text(x, 0, &FONT_XS, left, tint, 0);
            x += text_w(&FONT_XS, left) + 10;
            if (extra) {
                ui_text(x, 0, &FONT_XS, section, RGB(232,150,60), 0);
                x += extra;
            }
            ui_text(x, 0, &FONT_XS, tala, gold, 0);
        } else {
            ui_text(120, 82, &FONT_XS, t, fg_col, 1);
            cm_param_text(CP_KALAM, cm_now(CP_KALAM), v, sizeof v);
            for (k = 0; k < 6; k++) t[k] = "KALAM "[k];
            for (j = 0; v[j]; j++) t[k++] = v[j];
            for (j = 0; j < 9; j++) t[k++] = "  GAMAKA "[j];
            cm_param_text(CP_GAMAKA, cm_get(CP_GAMAKA), v, sizeof v);
            for (j = 0; v[j]; j++) t[k++] = v[j];
            t[k] = 0;
            ui_text(120, 100, &FONT_XS, t, fg_col, 1);
        }
        if (concert) {                            /* the four knobs, 1 to 4, as they sit on the panel */
            char knob[4][32] = {"^KAL^ ", "^GAM^ ", "", ""};
            int wide = 0;
            cm_param_text(CP_KALAM, cm_now(CP_KALAM), knob[0] + 6, sizeof knob[0] - 6);
            cm_param_text(CP_GAMAKA, cm_get(CP_GAMAKA), knob[1] + 6, sizeof knob[1] - 6);
            cm_param_text(CP_SRUTI, cm_get(CP_SRUTI), knob[2], sizeof knob[2]);
            voice_label(knob[3], sizeof knob[3], 0);
            for (i = 0; i < 4; i++) wide += text_w(&FONT_XS, knob[i]) - (i < 2 ? 2 * text_w(&FONT_XS, "^") : 0);
            int gap = (236 - wide) / 3 < 14 ? (236 - wide) / 3 : 14, x = (240 - wide - 3 * gap) / 2;
            for (i = 0; i < 4; i++) x += ui_control(x, 13, knob[i], 0) + gap;
        }
    }
message:
    if (!concert)
        message_box(30);
    cv_blit(0, concert ? 213 : 120);
}

void ui_splash(int f)
{
    int a = f >= UI_SPLASH_N - 1 ? 31 : f * 31 / (UI_SPLASH_N - 1);
    uint16_t c = (uint16_t)(((a * 30 / 31) << 11) | ((a * 58 / 31) << 5) | (a * 24 / 31));
    cv_begin(240,194,ink);
    place(0,0,8,0,0);
    int t=f*55;
    cm_status_t intro={0};
    intro.tanpura[(f/7)%4]=.7f;
    backdrop(t);
    place(120,32,9,0,10);
    drone_player(&intro,t);
    rhythm_player(170,34,0,f%7,t);
    place(37,82,9,-3,25);
    drummer(37,82,f%7,(f+3)%7,t,0);
    place(203,82,9,3,25);
    rhythm_player(203,82,1,f%5,t);
    place(120,52,10,0,8);
    seated(120,52,3,1,lotus,honey);
    face(120,52,14,1,0,f==16,0,honey);
    fiddle_pose(120,54,1,wave(f*60,760,11),2,honey);
    cv_blit(0,0);
    cv_begin(240,46,plum);
    cv_rect(0,0,240,2,gold);
    ui_text(120,3,&FONT_M,"FM1 CARNATIC",silk,1);
    ui_text(120,30,&FONT_XS,"SA   RI   GA   MA   PA   DHA   NI   SA",c,1);
    cv_blit(0,194);
}

void ui_init(void)
{
    show.live=ui.paused=ui.playing=0;
    play_held=0;
    play_stage=cm_get(CP_STAGE)<ST_CONCERT?cm_get(CP_STAGE):ST_AUTO;       /* (an older save may hold a concert) */
    cm_set(CP_STAGE,play_stage);
    uint32_t i;
    forget_views();
    singer_use(2), singer_use(0), singer_use(singer_number(cm_get(CP_VOICE)));
    memset(overrides,0,sizeof overrides);
    study.flow=1;
    study.active=study.ex=study.mode=study.line=study.speed=study.current=study.part=0;
    study.bpm=60;
    studio_init();
    layers=tala_focus=0;
    memset(pr_at,0,sizeof pr_at);
    ui.btn_prev = plat_buttons();
    ui.keys_prev = plat_keys();
    for (i = 0; i < (uint32_t)NE; i++)
        (void)plat_enc((int)i);
    lcd_fill(0, 0, 240, 240, bg_col);
}

void ui_input_only(void) { input(); }

void ui_frame(void)
{
    uint32_t now = plat_ms();
    input();
    raga_keep(now);
    practice_keep(now);
    places_keep(now);
    ann_tick(now);
    if (ann_where())
        announce(CP_RAGA, 0);
    if (now - ui.last_draw >= 32u) {
        ui.last_draw = now;
        draw();
    }
    int stage=cm_get(CP_STAGE), lit=ui.playing || (ui.paused && now/400u%2u);        /* paused: it blinks */
    uint32_t music=1u<<(stage==ST_CONCERT?B_GLO:stage==ST_CONCERT_RTP?B_EDIT:B_PLAY);
    plat_leds((studio.page || study.active?1u<<B_SEQ:0u) | (lit?music:0u) | (layers && !(layers&PR_PAUSE)?1u<<B_PLAY:0u) |
              (layers&1?1u<<B_ENV:0u) | (layers&2?1u<<B_LFO:0u),plat_keys());
}
