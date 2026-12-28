/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by cm.c. The concerts' players (docs/PLAYERS.md): one all the evening, another for each raga, or several within
 * a raga. The player's own choice opens the concert and sings its mangalam, and is what SAVE and the settings keep. A change
 * comes in the breath before a piece, or where a phrase begins. A song logs it as any turn of the knob, so it plays back. */
enum { RO_VARNAM, RO_BRISK, RO_SLOW, RO_ALAPANA, RO_TANAM, RO_PALLAVI, RO_SWARAM, RO_LIGHT, RO_N };
static const struct { uint8_t voice, fit[RO_N]; } GUESTS[] = {      /* 0 never .. 3 at home there */
    /*                varnam brisk slow alapana tanam pallavi swaram light */
    {VX_VEENA,        {3, 2, 3, 3, 3, 2, 1, 2}},
    {VX_VIOLIN,       {2, 2, 3, 3, 2, 3, 3, 2}},
    {VX_FLUTE,        {2, 3, 2, 2, 1, 2, 2, 3}},
    {VX_NADASWARAM,   {2, 2, 2, 3, 0, 1, 1, 2}},
    {VX_SWARA,        {3, 3, 3, 3, 2, 3, 3, 3}},
    {VX_SWARA_WOMAN,  {3, 3, 3, 3, 2, 3, 3, 3}},
    {VX_MANDOLIN,     {2, 3, 1, 1, 2, 1, 3, 2}},
    {VX_CHITRAVINA,   {1, 1, 3, 3, 2, 2, 1, 2}},
    {VX_SAX,          {1, 2, 2, 3, 0, 1, 2, 2}},
    {VX_GUITAR,       {1, 2, 2, 2, 2, 1, 2, 2}},
    {VX_VIOLA,        {1, 1, 2, 2, 1, 1, 1, 1}},
    {VX_JALA,         {0, 2, 0, 0, 0, 0, 0, 2}},
};
#define NGUEST ((int)(sizeof GUESTS / sizeof *GUESTS))
#define BAND_STAY (45u * (uint32_t)VX_SR / VX_BLOCK)      /* within a raga a player keeps at least this long */
static struct { int home, last; uint8_t key, items, mode; uint32_t used, rs, blocks; } band = {.home = -1, .last = -1};
static volatile uint8_t band_ui;
static volatile int8_t band_home_ui = -1;

static int band_weight(int i, int role, const raga_t *g, int kalam, int sruti, int midway)   /* 0: not this one */
{
    int v = GUESTS[i].voice, w = 2 * GUESTS[i].fit[role], shaken = 0;
    for (int k = 0; k < g->n; k++) shaken += g->gamaka[k] == GK_KU || g->gamaka[k] == GK_KL || g->gamaka[k] == GK_MV;
    if (!w || (v == VX_JALA && shaken > 1) || (v == VX_NADASWARAM && midway)) return 0;      /* (bowls cannot slide; the tavil's
                                                                                               * company does not walk in mid-song) */
    if (kalam >= 90) w += v == VX_FLUTE || v == VX_MANDOLIN ? 2 : v == VX_CHITRAVINA ? -1 : 0;
    if (kalam <= 60) w += v == VX_VEENA || v == VX_CHITRAVINA || v == VX_NADASWARAM ? 2 : v == VX_MANDOLIN ? -1 : 0;
    if (sruti >= 5) w += v == VX_SWARA_WOMAN ? 2 : v == VX_SWARA ? -3 : 0;      /* (men sing from about C, women from about G) */
    else if (sruti <= 3) w += v == VX_SWARA ? 1 : v == VX_SWARA_WOMAN ? -2 : 0;
    return w < 1 ? 1 : w * w;
}
static int band_pick(int role, int midway)
{
    int w[NGUEST], sum = 0, i;
    for (i = 0; i < NGUEST; i++) {
        w[i] = GUESTS[i].voice == par[CP_VOICE] ? 0 : band_weight(i, role, R(), kalam_now(), par[CP_SRUTI], midway);
        if (w[i] && band.used >> GUESTS[i].voice & 1) w[i] = 1;      /* (the ones not heard yet first) */
        sum += w[i];
    }
    band.rs = band.rs * 1664525u + 1013904223u;
    int at = (int)((band.rs >> 8) % (uint32_t)(sum ? sum : 1));
    for (i = 0; i < NGUEST - 1 && at >= w[i]; i++) at -= w[i];
    return GUESTS[i].voice;
}
static void band_seat(int v)
{
    if (v == par[CP_VOICE]) return;
    if (edit_part == PART_VIOLIN && !vx_has_violin(v)) edit_part = PART_LEAD;
    do_set(CP_VOICE, v);
    par_ui[CP_VOICE] = par[CP_VOICE];
    band.used |= 1u << v, band.blocks = 0;
}
static int band_on(void) { return band.mode && par[CP_STAGE] >= ST_CONCERT && sg.mode != CM_SONG_PLAY && !closing && !nheld; }
static void band_guest(int v)
{
    if (band.home < 0) band.home = par[CP_VOICE], band_home_ui = (int8_t)band.home;
    band_seat(v);
}
static void band_back(void)                /* the player's own again */
{
    int v = band.home;
    band.home = -1;
    if (v >= 0) band_seat(v);
    band_home_ui = -1;
}
static void band_item(int form)
{
    static const uint8_t role[CF_N] = {RO_LIGHT, RO_VARNAM, RO_BRISK, RO_ALAPANA, RO_ALAPANA, RO_LIGHT, RO_LIGHT};
    int first = !band.items;
    if (first) band.used = 1u << par[CP_VOICE], band.rs = seed ^ 0x5EA7u;
    band.items = 1, band.key = 1;
    if (first || !band_on()) return;
    if (form == CF_MANGALAM) band_back();
    else band_guest(band_pick(role[form], 0));
}
static void band_raga(void) { if (band_on()) band_guest(band_pick(RO_SWARAM, 1)); }      /* the ragamalika's next */
static int band_part(const comp_ev_t *e)   /* where in the raga: 0 no place to change */
{
    if (e->stage == ST_ALAPANA)
        return e->part == PT_AKSHIPTIKA ? 1 : e->part == PT_VARDHANI || e->part == PT_STHAYI ? 2 : e->part == PT_MAKARINI ? 3 : 0;
    if (e->part == PT_SWARA) return 7;
    if (e->part == PT_NIRAVAL) return 6;
    return e->stage == ST_TANAM ? 4 : e->part == PT_THEME || e->part == PT_SANGATI ? 5 : 0;
}
static void band_note(const comp_ev_t *e)  /* before a note of the lead's */
{
    static const uint8_t role[8] = {0, RO_ALAPANA, RO_ALAPANA, RO_ALAPANA, RO_TANAM, RO_PALLAVI, RO_PALLAVI, RO_SWARAM};
    int k;
    if (band.mode != BAND_WITHIN || !band.items || e->prev != RAGA_NONE || !band_on() ||
        (now_.form != CF_MAIN && now_.form != CF_SLOW) || !(k = band_part(e)) || k == band.key || band.blocks < BAND_STAY) return;
    band.key = (uint8_t)k;
    band_guest(band_pick(k == 5 && now_.form == CF_SLOW ? RO_SLOW : role[k], e->stage != ST_ALAPANA));
}
static void band_set(int m)
{
    band.mode = (uint8_t)m;
    if (!m) band_back();
}

/* ---- the app's */
int cm_band_get(void) { return band_ui; }
int cm_home_voice(void) { return band_home_ui; }
