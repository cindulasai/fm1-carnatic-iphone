/* SPDX-License-Identifier: GPL-3.0-only */
/* fm1_native.h: plat.h for a phone or a tablet, after fm1-carnatic's host/cm_host.c. A unity build, as the firmware is. */
#include "fm1_native.h"
#include <string.h>
#define __attribute__(x)

/* ------------------------------------------------------------ screen --- */
static uint16_t fb[240 * 240], fb_out[240 * 240];
static uint32_t fb_rev;
static void lcd_sync(void) {}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    for (uint32_t j = y; j < y + h && j < 240u; j++)
        for (uint32_t i = x; i < x + w && i < 240u; i++)
            fb[j * 240u + i] = c;
    fb_rev++;
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)   /* px: big-endian */
{
    for (uint32_t j = 0; j < h && y + j < 240u; j++)
        for (uint32_t i = 0; i < w && x + i < 240u; i++)
            fb[(y + j) * 240u + x + i] = (uint16_t)(px[j * w + i] >> 8 | px[j * w + i] << 8);
    fb_rev++;
}
#include "firmware/src/gfx.c"

/* ---------------------------------------------------------- platform --- */
#include "firmware/src/app/plat.h"
#include "firmware/src/app/master.h"
#include "firmware/hal/fm1_flash_guard.h"
#include "firmware/src/storage.c"

static uint64_t frames;
static uint32_t boot_ms, rnd, knob = 900;
static uint32_t btn, keys, btn_up, key_up;      /* held; let go, once the app has seen them down */
static uint32_t btn_seen, key_seen;
static int32_t enc_acc[NE];
static uint32_t lit_btn, lit_keys;

uint32_t plat_ms(void) { return boot_ms + (uint32_t)(frames * 10u / 441u); }
uint32_t plat_buttons(void) { btn_seen |= btn; return btn; }
uint32_t plat_keys(void) { key_seen |= keys; return keys; }
int32_t plat_enc(int role)
{
    int32_t v;
    if (role < 0 || role >= NE)
        return 0;
    v = enc_acc[role];
    enc_acc[role] = 0;
    return v;
}
uint32_t plat_master(void) { return master_curve(knob); }
uint32_t plat_master_raw(void) { return knob; }
void plat_leds(uint32_t b, uint32_t k) { lit_btn = b; lit_keys = k; }
void plat_glow(int on) { (void)on; }
void plat_screen(int on) { (void)on; }
void plat_play_red(int red) { (void)red; }
int plat_midi_in(uint32_t *pkt) { (void)pkt; return 0; }
void plat_midi_out(uint32_t pkt) { (void)pkt; }
uint32_t plat_cpu_pct(void) { return 0; }
uint32_t plat_xruns(void) { return 0; }
uint32_t plat_cpu_peak(void) { return 0; }
int32_t plat_battery(void) { return -1; }       /* the device shows its own */
int plat_usb_power(void) { return 1; }
uint32_t plat_random(void) { return rnd; }

/* the firmware's own storage (storage.c) on a flash in memory: the same saves as the FM-1's */
static uint8_t nor[FM1_FLASH_SIZE];
static uint32_t nor_rev;
static int nor_ready;
uint8_t *fm1_flash(void)
{
    if (!nor_ready)
        memset(nor, 0xFF, sizeof nor);
    nor_ready = 1;
    return nor;
}
uint32_t fm1_flash_rev(void) { return nor_rev; }
/* the sectors the firmware may write (fm1_flash_guard.h) */
/* the songs' sectors last: a save from before the songs (FCS1) is the first three parts alone */
static const uint32_t PART[4][2] = {{0x97000u, 0x9F000u}, {0xDC000u, 0xE0000u}, {0xFC000u, 0xFE000u}, {0xA1000u, 0xCB000u}};
static const uint8_t SAVE_ID[4] = {'F', 'C', 'S', '2'};
void fm1_save(uint8_t out[FM1_SAVE_SIZE])
{
    uint8_t *p = out + 4;
    memcpy(out, SAVE_ID, 4);
    for (int i = 0; i < 4; i++) {
        memcpy(p, fm1_flash() + PART[i][0], PART[i][1] - PART[i][0]);
        p += PART[i][1] - PART[i][0];
    }
}
int fm1_load(const uint8_t *in, size_t len)
{
    const uint8_t *p;
    int parts = 4;
    if (in && len == 4u + 14u * 4096u && !memcmp(in, "FCS1", 4))
        parts = 3;                     /* an older save: the songs stay as they are */
    else if (!in || len != FM1_SAVE_SIZE || memcmp(in, SAVE_ID, 4))
        return 0;
    p = in + 4;
    for (int i = 0; i < parts; i++) {
        memcpy(fm1_flash() + PART[i][0], p, PART[i][1] - PART[i][0]);
        p += PART[i][1] - PART[i][0];
    }
    nor_rev++;
    return 1;
}
static int st_read(uint32_t off, void *dst, uint32_t n)
{
    if (!FL_IN(off, n, 0u, FM1_FLASH_SIZE))
        return -1;
    memcpy(dst, nor + off, n);
    return 0;
}
static int st_erase(uint32_t off)
{
    if (!FL_STORE_OK(off, 4096u) || off & 4095u)
        return -2;
    memset(nor + off, 0xFF, 4096u);
    nor_rev++;
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    if (!FL_STORE_OK(off, n))
        return -2;
    for (uint32_t i = 0; i < n; i++)
        nor[off + i] &= ((const uint8_t *)src)[i];
    nor_rev++;
    return 0;
}
int plat_store_load(uint32_t obj, void *dst, uint32_t max) { return st_load(obj, dst, max); }
int plat_store_save(uint32_t obj, const void *src, uint32_t len) { return st_save(obj, src, len); }
int plat_store_load_copy(uint32_t obj, uint32_t copy, void *dst, uint32_t max, uint32_t *seq)
{ return st_load_copy(obj, copy, dst, max, seq); }
int plat_store_save_copy(uint32_t obj, uint32_t copy, const void *src, uint32_t len)
{ return st_save_copy(obj, copy, src, len); }
int plat_store_noted(uint32_t obj, uint32_t *used, void (*each)(uint32_t))
{
    uint32_t base, n = 0;
    int v = st_tail(obj, &base, &n, each);
    *used = n * 100u / ST_TAIL_N;
    return v;
}
int plat_store_note(uint32_t obj, uint32_t v) { return st_tail_add(obj, v); }

/* songs, as plat_fm1.c does them */
int plat_song(int place, uint32_t *info, uint32_t *secs)
{
    st_songs();
    if ((unsigned)place >= PLAT_SONGS || !st_song_blocks(place))
        return 0;
    *info = st_song[place].info, *secs = st_song[place].secs;
    return 1;
}
int plat_song_load(int place, void *dst, uint32_t max) { return st_song_load(place, dst, max); }
int plat_song_blocks(int place) { st_songs(); return (unsigned)place < PLAT_SONGS ? st_song_blocks(place) : 0; }
int plat_songs_room(void) { uint8_t map[6]; return st_songs_free(map); }
int plat_song_drop(int place) { return st_song_drop(place); }
int plat_song_save(int place, uint32_t info, uint32_t secs, const void *const part[3], const uint32_t size[3])
{ return st_song_save(place, info, secs, part, size); }
int plat_songs_clear(void) { return st_songs_clear(); }

static int ann_wire_send(const uint8_t *p, uint32_t n) { (void)p; (void)n; return 0; }
#include "firmware/src/announce.c"

/* ---------------------------------------------------------------- app --- */
#include "firmware/src/app/app.h"
void host_text(const char *s, int x, int w) { (void)s; (void)x; (void)w; }
#include "firmware/src/dsp/raga.h"
#include "firmware/src/dsp/voices.h"
#include "firmware/src/app/cui.c"

/* ------------------------------------------------------------ library --- */
static uint32_t last_frame;

void fm1_boot(uint32_t random)
{
    fm1_flash();
    st_song_read = 0;
    rnd = random;
    boot_ms = 1000u;
    frames = 0;
    last_frame = 0;
    memset(&ui, 0, sizeof ui);
    btn = keys = btn_up = key_up = 0;
    cm_init();
    settings_load();
    settings_apply();
    ui_init();
}

void fm1_button(int b, int down)
{
    if (b < 0 || b >= NB)
        return;
    if (down) {
        btn |= 1u << b;
        btn_up &= ~(1u << b);
        btn_seen &= ~(1u << b);
    } else
        btn_up |= btn & 1u << b;
}
void fm1_key(int k, int down)
{
    if (k < 0 || k >= NKEYS)
        return;
    if (down) {
        keys |= 1u << k;
        key_up &= ~(1u << k);
        key_seen &= ~(1u << k);
    } else
        key_up |= keys & 1u << k;
}
void fm1_turn(int enc, int clicks)
{
    if (enc >= 0 && enc < NE && clicks > -1000 && clicks < 1000)
        enc_acc[enc] += clicks;
}
void fm1_master(int k) { knob = k < 0 ? 0u : k > 1023 ? 1023u : (uint32_t)k; }
void fm1_release_all(void) { btn_up |= btn; key_up |= keys; }

void fm1_run(float *lr)
{
    static int32_t buf[2 * FM1_BLOCK];
    uint32_t now, go;
    cm_render(buf, FM1_BLOCK, plat_master() * ui_gain_q12 >> 12);
    for (int i = 0; i < 2 * FM1_BLOCK; i++) {
        float s = (float)buf[i] * (1.0f / 8388608.0f);
        lr[i] = s > 1.0f ? 1.0f : s < -1.0f ? -1.0f : s;
    }
    frames += FM1_BLOCK;
    now = plat_ms();
    if (now - last_frame >= 16u) {
        last_frame = now;
        ui_frame();
    } else
        ui_input_only();
    /* a press is let go only once the app has seen it: the shortest tap counts */
    go = btn_up & btn_seen;
    btn &= ~go;
    btn_up &= ~go;
    go = key_up & key_seen;
    keys &= ~go;
    key_up &= ~go;
}

const uint16_t *fm1_screen(void)
{
    memcpy(fb_out, fb, sizeof fb_out);
    return fb_out;
}
uint32_t fm1_screen_rev(void) { return fb_rev; }
uint32_t fm1_lit_buttons(void) { return lit_btn; }
uint32_t fm1_lit_keys(void) { return lit_keys; }

static void put(char *o, int max, const char *s)
{
    int i = 0;
    for (; s && s[i] && i < max - 1; i++)
        o[i] = s[i];
    o[i] = 0;
}

/* The parameter an encoder turns now, -1: something else (the order of the tests is input()'s in cui.c) */
static int enc_param(int r)
{
    if (ui.page == PAGE_TONE || layers || (ui.page == PAGE_MAIN && (studio.page || study.active)))
        return -1;
    if (r == EN_PRESET && (studio.page || study.active))
        return -1;
    if (ui.page != PAGE_MAIN && r != EN_PRESET)      /* SCL's pages are for reading: only the raga turns */
        return -1;
    return ENC_PARAM[r];
}

static void tone_label(int r, char *name, char *value)
{
    if (r >= EN_K1 || r == EN_PRESET) {
        int k = r == EN_PRESET ? TN_CHAR : TN_K1 + r - EN_K1;
        if (r >= EN_K1 && !cm_tone_hi(k))
            return;
        put(name, 16, cm_tone_name(k));
        cm_tone_text(k, value, 32);
    } else if (r == EN_SELECT)
        put(name, 16, "PART");
    else if (cm_part() == PART_LEAD && vx_singer(cm_get(CP_VOICE)))
        put(name, 16, "SINGER");
    else if (cm_has_violin() && cm_part() <= PART_VIOLIN)
        put(name, 16, "VIOLIN");
}

void fm1_enc_label(int r, char name[16], char value[32])
{
    static const char *const BOOK[NE] = {"LINE", "EXERCISE", "RAGA", "TEMPO", "SPEED", "AUTO", "LEAD"};
    static const char *const DRILL[NE] = {"LINE", "SET", "RAGA", "TEMPO", "TUNE", "AUTO", "LEAD"};
    int p;
    name[0] = value[0] = 0;
    if (r < 0 || r >= NE)
        return;
    p = enc_param(r);
    if (p >= 0) {
        put(name, 16, p == CP_VOICE ? "LEAD" : p == CP_LEAD ? "LEAD LEVEL" : cm_param(p)->name);
        cm_param_text(p, cm_get(p), value, 32);
        return;
    }
    if (ui.page == PAGE_MAIN && studio.page) {
        if (r == EN_K4)
            put(name, 16, "LEAD"), cm_param_text(CP_VOICE, cm_get(CP_VOICE), value, 32);
        else if (studio.page == 2 && studio.mode != PROGRESS)
            put(name, 16, DRILL[r]);
        else if (r == EN_SELECT && studio.page != 2)
            put(name, 16, "CHOOSE");
    } else if (layers) {
        if (panel_id() == 1 && r != EN_SELECT && r != EN_ALGO)
            tone_label(r, name, value);
        else
            put(name, 16, r >= EN_K1 ? panels[panel_id()].label[r - EN_K1] : r == EN_SELECT ? "PAGE" :
                r == EN_PRESET ? (tala_focus ? "TALA" : "TYPE") : tala_focus ? "JATI" : "FIRST");
    } else if (ui.page == PAGE_MAIN && study.active) {
        put(name, 16, BOOK[r]);
        if (r == EN_K4)
            cm_param_text(CP_VOICE, cm_get(CP_VOICE), value, 32);
        if (r == EN_PRESET)
            put(value, 32, raga_get(study_id())->name);
    } else if (ui.page == PAGE_TONE)
        tone_label(r, name, value);
    else if (ui.page == PAGE_NOTES && r == EN_SELECT)
        put(name, 16, "PAGE");
    else if (r == EN_PRESET)
        put(name, 16, "RAGA"), put(value, 32, raga_get(view_raga())->name);
}

int fm1_enc_options(int r, int *chosen)
{
    int p = r >= 0 && r < NE ? enc_param(r) : -1;
    *chosen = 0;
    if (p < 0)
        return 0;
    if (p == CP_RAGA)
        return *chosen = catalog_pos(cm_get(p)), RAGA_N;
    if (p == CP_VOICE)
        return *chosen = voice_pos(cm_get(p)), (int)sizeof voice_order;
    if (p == CP_STAGE)                               /* the knob stops at PALLAVI: the concerts have buttons of their own */
        return *chosen = play_stage, ST_PALLAVI + 1;
    *chosen = cm_get(p) - cm_param(p)->lo;
    return cm_param(p)->hi - cm_param(p)->lo + 1;
}
void fm1_enc_option(int r, int j, char text[32])
{
    int chosen, n = fm1_enc_options(r, &chosen), p;
    text[0] = 0;
    if (j < 0 || j >= n)
        return;
    p = enc_param(r);
    if (p == CP_VOICE && vx_singer(voice_order[j]))
        put(text, 32, voice_order[j] == VX_SWARA ? "VOCAL MALE" : "VOCAL FEMALE");
    else
        cm_param_text(p, p == CP_RAGA ? catalog[j] : p == CP_VOICE ? voice_order[j] : cm_param(p)->lo + j, text, 32);
}

void fm1_key_label(int k, char text[16], int *octave)
{
    const raga_t *g = raga_get(ui.page == PAGE_MAIN && (studio.page || study.active) ? view_raga() : cm_now(CP_RAGA));
    int L;
    text[0] = 0;
    *octave = 0;
    if (k < 0 || k >= NKEYS)
        return;
    L = key_swara(k, ui.octave, g);
    if (L > -100) {
        put(text, 16, raga_swara_name(g, L));
        *octave = raga_octave(g, L);
    } else if (-100 - L <= RAGA_NPRAY + 1) {
        char a[] = "PHRASE 1";
        int j = -100 - L;
        a[7] = (char)('1' + j);
        put(text, 16, j < RAGA_NPRAY ? a : j == RAGA_NPRAY ? "UP" : "DOWN");
        *octave = 9;
    }
}

void fm1_status(fm1_status_t *s)
{
    cm_status_t c;
    cm_status(&c);
    s->playing = ui.playing || (layers && !(layers & PR_PAUSE));
    s->akshara = c.akshara;
    s->aksharas = c.aksharas;
    s->swara_key = -1;
    if (c.swara >= 0) {
        const raga_t *g = raga_get(cm_now(CP_RAGA));
        int L = c.octave * g->n + c.swara;
        for (int k = 0; k < NKEYS && s->swara_key < 0; k++)
            if (key_swara(k, ui.octave, g) == L)
                s->swara_key = k;
    }
}
