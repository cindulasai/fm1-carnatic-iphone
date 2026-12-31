/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by cm.c. FX's PLAYERS page: who plays and how loud, in one place, with presets planned for each kind of lead.
 * docs/PLAYERS.md has the plan and the measurements. */
enum { MIXES = 8, MIX_YOURS = MIXES };                  /* after the presets: the player's own */
typedef struct { uint8_t who, over, tanpura, lead, reverb, side, violin; } mix_t;
/* over: how far the lead is above the drums, dB; who: the PLAYERS rows of recital.h */
static const mix_t mixes[MIXES] = {
    {0, 0, 70, 85, 30, 50, 50},                         /* the factory's, whatever the lead */
    {2, 11, 60, 85, 18, 50, 40},                        /* a small room */
    {1, 0, 80, 85, 42, 50, 60},                         /* no drums */
    {3, 10, 65, 85, 28, 70, 50},                        /* the ghatam beside the mridangam */
    {4, 9, 65, 85, 26, 70, 50},                         /* the kanjira */
    {0, 4, 50, 80, 22, 80, 40},                         /* the drums in front */
    {1, 0, 100, 40, 12, 50, 20},                        /* the lead only hints: sing or play over it */
    {5, 10, 65, 85, 30, 70, 50},                        /* the morsing in the kanjira's place */
};
typedef struct { int8_t over, reverb; const char *name[MIXES]; } family_t;    /* what differs by the kind of lead */
static const family_t family[] = {
    {0, 0, {"FULL CONCERT", "CHAMBER", "VOICE + VIOLIN", "WITH GHATAM", "WITH KANJIRA", "LAYA FEAST", "SING ALONG", "WITH MORSING"}},
    /* plucked: each note dies away under the drums, so they give more room; the ring carries the hall */
    {2, 4, {"FULL CONCERT", "HOUSE CONCERT", "STRINGS ALONE", "VEENA KUTCHERI", "WITH KANJIRA", "LAYA FEAST", "PLAY ALONG", "WITH MORSING"}},
    {0, 0, {"FULL CONCERT", "CHAMBER", "NO DRUMS", "WITH GHATAM", "WITH KANJIRA", "LAYA FEAST", "PLAY ALONG", "WITH MORSING"}},
    /* bowls: the quietest and shortest notes of all */
    {3, 6, {"FULL CONCERT", "CHAMBER", "WATER ALONE", "WITH GHATAM", "WITH KANJIRA", "LAYA FEAST", "PLAY ALONG", "WITH MORSING"}},
    {0, -4, {"FULL CONCERT", "CHAMBER", "NO DRUMS", "WITH GHATAM", "BHAJAN", "LAYA FEAST", "PLAY ALONG", "WITH MORSING"}},
    {-1, 8, {"FULL CONCERT", "STUDIO", "OPEN SPACE", "WITH GHATAM", "WITH KANJIRA", "GROOVE", "PLAY ALONG", "WITH MORSING"}},
};
static const char *const melam_name[MIXES] = {"PERIYA MELAM", "ONE TAVIL", "TEMPLE DAWN", "TWO TAVILS", "TAVIL + TALAM", "PROCESSION", "PLAY ALONG", "TEMPLE HALL"};
static const mix_t temple_mix[MIXES] = {                     /* the nadaswaram's own company, out of doors or in a stone hall */
    {0, 0, 70, 85, 30, 50, 50}, {2, 9, 65, 85, 24, 50, 50}, {1, 0, 85, 80, 58, 50, 50}, {3, 7, 65, 85, 28, 60, 50},
    {4, 8, 65, 85, 28, 70, 50}, {0, 4, 55, 100, 8, 70, 50}, {1, 0, 100, 40, 12, 50, 50}, {0, 8, 75, 85, 58, 50, 50},
};
/* each lead at the factory's levels: its family, and how far above the drums it is in a kriti, half dB, measured */
static const struct { uint8_t family, over; } seat[VX_NLEAD] = {
    [VX_VEENA] = {1, 23}, [VX_VIOLIN] = {2, 18}, [VX_FLUTE] = {2, 16}, [VX_GUITAR] = {1, 17}, [VX_NADASWARAM] = {0, 15},
    [VX_VOCAL] = {0, 18}, [VX_MANDOLIN] = {1, 17}, [VX_CHITRAVINA] = {1, 15}, [VX_SAX] = {2, 15}, [VX_KEYS] = {2, 17},
    [VX_VIOLA] = {2, 21}, [VX_SLIDE] = {1, 14}, [VX_JALA] = {3, 13}, [VX_HARMONIUM] = {4, 20}, [VX_FUSION] = {5, 23},
    [VX_SWARA] = {0, 18}, [VX_ELECTRIC] = {2, 22}, [VX_SWARA_WOMAN] = {0, 16}, [VX_SWARA_GIRL] = {0, 17}, [VX_SWARA_BOY] = {0, 21}, [VX_SYNTH] = {5, 23},
};
typedef struct { uint8_t who, side, side2, own[2], violin, level[4]; } mix_now_t;   /* level: tanpura, mridangam, lead, reverb */
static mix_now_t yours;
static int yours_kept;

static void mix_plan(int i, mix_now_t *m)
{
    int v = cm_get(CP_VOICE), temple = v == VX_NADASWARAM;
    const mix_t *x = temple ? &temple_mix[i] : &mixes[i];
    const family_t *f = &family[seat[v].family];
    int lead = x->lead, drum = 75, reverb = x->reverb;
    if (i && x->over) {                                 /* the lead's level is a square law, the drums' is not */
        static const float adds[] = {0, 0, -1, 0, -1.2f, 2.6f};     /* dB: the company beside the full group's, measured */
        if (seat[v].over < 12) lead = 100;              /* (a soft lead comes forward before the drums go back) */
        float room = .5f * seat[v].over + 12.041f * fm_log2f(lead / 85.f) - adds[x->who] - (float)(x->over + (temple ? 0 : f->over));
        drum = (int)(75.f * fm_exp2f(room / 6.0206f) + .5f);
        if (drum > 100) {                               /* (the drums at their most: the lead makes room) */
            lead = (int)(lead * fm_exp2f((2.4988f - room) / 12.041f) + .5f);
            drum = 100;
        }
    }
    if (i && !temple) reverb = clampi(reverb + f->reverb, 0, 100);
    *m = (mix_now_t){x->who, x->who == 4 ? 50 : x->side, x->who == 3 ? 50 : x->side, {50, 50}, cm_has_violin() ? x->violin : 0,
                     {x->tanpura, (uint8_t)drum, (uint8_t)lead, (uint8_t)reverb}};
}
static void mix_take(mix_now_t *m)
{
    const volatile uint8_t *t = tone[TN_PLAYERS];
    *m = (mix_now_t){cm_get(CP_VOICE) == VX_NADASWARAM && t[TN_CHAR] == 5 ? 0 : t[TN_CHAR], t[TN_K3], t[TN_K4], {t[TN_K1], t[TN_K2]},
                     (uint8_t)cm_violin_level(), {(uint8_t)cm_get(CP_TANPURA), (uint8_t)cm_get(CP_MRIDANGAM), (uint8_t)cm_get(CP_LEAD), (uint8_t)cm_get(CP_REVERB)}};
}
static void mix_give(const mix_now_t *m)
{
    volatile uint8_t *t = tone[TN_PLAYERS];
    t[TN_CHAR] = m->who, t[TN_K1] = m->own[0], t[TN_K2] = m->own[1], t[TN_K3] = m->side, t[TN_K4] = m->side2;
    cm_set_violin_level(m->violin);
    for (int i = 0; i < 4; i++)
        cm_set(CP_TANPURA + i, m->level[i]);
    tone_dirty = 1;
}
int cm_mix(void)                                        /* the preset the players are at, MIX_YOURS: none of them */
{
    mix_now_t now, m;
    mix_take(&now);
    for (int i = 0; i < MIXES; i++) {
        mix_plan(i, &m);
        unsigned k = 0;                                 /* (all bytes, no padding) */
        while (k < sizeof m && ((const uint8_t *)&now)[k] == ((const uint8_t *)&m)[k]) k++;
        if (k == sizeof m) return i;
    }
    return MIX_YOURS;
}
void cm_mix_set(int i)
{
    mix_now_t m;
    if (cm_mix() == MIX_YOURS) {                                      /* (to turn back to) */
        int violin = yours_kept ? yours.violin : 50;
        mix_take(&yours), yours_kept = 1;
        yours.who = tone[TN_PLAYERS][TN_CHAR];                        /* (the morsing waits while the nadaswaram plays) */
        if (!cm_has_violin()) yours.violin = (uint8_t)violin;
    }
    if (i == MIX_YOURS) { if (yours_kept) mix_give(&yours); return; }
    mix_plan(clampi(i, 0, MIXES - 1), &m);
    mix_give(&m);
}
static const char *mix_name(int i)
{
    return i == MIX_YOURS ? "YOUR MIX" : cm_get(CP_VOICE) == VX_NADASWARAM ? melam_name[i] :
           i == 3 && cm_get(CP_VOICE) != VX_VEENA ? "WITH GHATAM" : family[seat[cm_get(CP_VOICE)].family].name[i];
}

static const int8_t players_param[TN_COUNT] = {0, CP_TANPURA, CP_MRIDANGAM, 0, CP_LEAD};
/* the level a row of the page sets, -1: a sound of its own */
static int page_param(int k)
{
    if (k <= TN_CHAR || k >= TN_COUNT) return -1;
    if (edit_part == PART_GROUP && k != TN_K3) return players_param[k];
    return edit_part == PART_HALL && k == TN_K4 ? CP_REVERB : -1;
}
