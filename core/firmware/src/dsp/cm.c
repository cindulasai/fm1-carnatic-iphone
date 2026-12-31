/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1 Carnatic engine (cm.h): parameters, commands, scheduling, the mix. */
#include "cm.h"
#include "voices.h"
#include "composer.h"
#include "fastmath.h"

int32_t *cm_usb_out;
volatile uint8_t cm_load;

static const cm_param_t PARAMS[CP_NPARAMS] = {
    {0, RAGA_N - 1, 0, "RAGA"},
    {0, TALA_N - 1, 0, "TALA"},
    {0, ST_NSTAGES - 1, ST_AUTO, "STAGE"},
    {40, 120, 70, "KALAM"},
    {0, 100, 50, "GAMAKA"},
    {0, VX_NLEAD - 1, VX_VEENA, "VOICE"},
    {0, 11, 0, "SRUTI"},
    {0, 100, 70, "TANPURA"},
    {0, 100, 75, "MRIDANGAM"},
    {0, 100, 85, "LEAD"},
    {0, 100, 30, "REVERB"},
};
static const char *const STAGE_NAME[ST_NSTAGES] = {"AUTO", "ALAPANA", "TANAM", "KRITI", "SWARAM", "PALLAVI", "CONCERT", "CONCERT RTP", "RTP RAGAMALIKA"};
static const char *const VOICE_NAME[VX_NLEAD] = {"VEENA", "VIOLIN", "FLUTE", "GUITAR", "NADASWARAM", "VOCAL MALE", "MANDOLIN", "CHITRAVINA", "SAXOPHONE",
    "KEYBOARD", "VIOLA", "SLIDE GUITAR", "JALATHARANGAM", "HARMONIUM", "FUSION", "VOCAL MALE","ELECTRIC VIOLIN",
    "VOCAL FEMALE","VOCAL FEMALE","VOCAL MALE","ANALOG SYNTH"};
static const char *const NOTE_NAME[12] = {"C 1", "C# 1.5", "D 2", "D# 2.5", "E 3", "F 4", "F# 4.5", "G 5", "G# 5.5",
                                         "A 6", "A# 6.5", "B 7"};   /* Sa's note and its kattai (the harmonium's
                                         * white keys 1-7 from C, a black key the half above: "4½"; the font is ASCII) */

const cm_param_t *cm_param(int p) { return p >= 0 && p < CP_NPARAMS ? &PARAMS[p] : 0; }

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void put(char *b, int len, const char *s)
{
    int i = 0;
    if (len <= 0)
        return;
    for (; s[i] && i < len - 1; i++)
        b[i] = s[i];
    b[i] = 0;
}

static void put_int(char *b, int len, int v)
{
    char t[12];
    int i = 0, neg = v < 0;
    unsigned u = neg ? 0u - (unsigned)v : (unsigned)v;
    do {
        t[i++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u && i < 11);
    {
        char o[13];
        int k = 0;
        if (neg)
            o[k++] = '-';
        while (i)
            o[k++] = t[--i];
        o[k] = 0;
        put(b, len, o);
    }
}

void cm_param_text(int p, int v, char *b, int len)
{
    const cm_param_t *d = cm_param(p);
    if (!d) {
        put(b, len, "");
        return;
    }
    v = clampi(v, d->lo, d->hi);
    switch (p) {
    case CP_STAGE: put(b, len, STAGE_NAME[v]); break;
    case CP_VOICE: put(b, len, VOICE_NAME[v]); break;
    case CP_SRUTI: put(b, len, NOTE_NAME[v]); break;
    case CP_RAGA: put(b, len, raga_get(v)->name); break;
    case CP_TALA: put(b, len, tala_get(v)->name); break;
    case CP_GAMAKA:
        put_int(b, len, v);
        {
            int i = 0;
            while (i < len - 1 && b[i])
                i++;
            if (i < len - 1)
                b[i] = '%', b[i + 1] = 0;
        }
        break;
    default: put_int(b, len, v); break;
    }
}

/* ------------------------------------------------------------------ commands ---
 * One producer (the main loop), one consumer (the render): a ring of small commands. */
#include "studio.h"
static int school_id=-1, school_speed, school_mode;
static float school_duration;
static int drill_pitch;
enum { C_BAND, C_VISIT, C_PAUSE, C_HOLD, C_AUTO, C_REPLY, C_DRILL, C_SCHOOL, C_SET, C_PLAY, C_KEY, C_SWARA, C_PHRASE, C_MEMORY, C_SEED, C_PANIC, C_CLOSE, C_LESSON, C_MARK, C_REC, C_SONG };
typedef struct { uint8_t op; int16_t a; int32_t b; } cmd_t;
#define NCMD 64u
static cmd_t cq[NCMD];
static volatile uint32_t cq_w, cq_r;
static volatile int mem_ui = MEM_KEEP;
static volatile int16_t par_ui[CP_NPARAMS];   /* what the app last set (cm_get) */

static void post(uint8_t op, int a, int b)
{
    uint32_t w = cq_w;
    if (w - cq_r >= NCMD)
        return;                           /* full: dropped (64 commands within one 6 ms block) */
    cq[w % NCMD] = (cmd_t){op, (int16_t)a, b};
    __asm__ volatile("" ::: "memory");
    cq_w = w + 1u;
}

/* Tone edits are independent of the composer. The interrupt samples the latest knob positions
 * once per block, so rapid turns coalesce and cannot fill the key/transport queue. */
static volatile uint8_t tone[TN_VOICES][TN_COUNT], tone_dirty;
/* Preserve the row order of CTN1 (flute, vocal) and CTN2 (adds violin). */
static const uint8_t tone_id[VX_NLEAD] = {
    [VX_FLUTE] = 0, [VX_VOCAL] = 1, [VX_VIOLIN] = 2, [VX_VEENA] = 3, [VX_GUITAR] = 4, [VX_NADASWARAM] = 5,
    [VX_MANDOLIN] = TN_MANDOLIN, [VX_CHITRAVINA] = TN_CHITRA, [VX_SAX] = TN_SAX,
    [VX_KEYS] = TN_KEYS, [VX_VIOLA] = TN_VIOLA, [VX_SLIDE] = TN_SLIDE,
    [VX_JALA] = TN_JALA, [VX_HARMONIUM] = TN_HARMONIUM, [VX_FUSION] = TN_FUSION, [VX_SWARA] = TN_SWARA, [VX_ELECTRIC] = TN_ELECTRIC,
    [VX_SWARA_WOMAN]=TN_WOMAN, [VX_SWARA_GIRL]=TN_GIRL, [VX_SWARA_BOY]=TN_BOY, [VX_SYNTH]=TN_SYNTH
};

/* Only the panel's edit target changes. The playing lead stays put. */
static int edit_part;
static volatile uint8_t violin_level[2];
int cm_has_violin(void) { return vx_has_violin(cm_get(CP_VOICE)); }
/* the keyboard's own company: violin, mridangam, ghatam (docs/KEYBOARD.md); any other PLAYERS choice brings its own */
int cm_two_drums(void) { return cm_get(CP_VOICE) == VX_KEYS && tone[TN_PLAYERS][TN_CHAR] == 0; }
void cm_tone_part(int part)
{
    edit_part = (unsigned)part < PART_COUNT && (part != PART_VIOLIN || cm_has_violin()) ? part : PART_LEAD;
}
int cm_part(void) { return edit_part; }
int cm_hall(void) { return tone[TN_HALL][TN_CHAR]; }
int cm_morsing(void) { return tone[TN_PLAYERS][TN_CHAR] == 5 && cm_get(CP_VOICE) != VX_NADASWARAM; }
static int tone_row(void)
{
    int id = tone_id[cm_get(CP_VOICE)];
    if (edit_part >= PART_DRONE) return TN_DRONE + edit_part - PART_DRONE;
    if (edit_part==PART_VIOLIN) return TN_BACKING + vx_singer(cm_get(CP_VOICE));
    return id;
}
int cm_violin_level(void) { return cm_has_violin() ? violin_level[vx_singer(cm_get(CP_VOICE))] : 0; }
void cm_set_violin_level(int value)
{
    if (cm_has_violin()) {
        violin_level[vx_singer(cm_get(CP_VOICE))] = (uint8_t)clampi(value, 0, 100);
        tone_dirty = 1;
    }
}

static int preset_max(int row) { return row == TN_HALL || row == TN_DRONE || row == TN_PLAYERS ? 5 : 7; }
#include "players.h"
static volatile int practice_mode;
/* FX's tanpura has one choice more than its sounds: the first, MY ENV, is the practice tanpura's own strings, plucking and
 * body on the raga's tanpura. Not on ENV's own page, which is that tanpura. */
static int env_choice(void) { return edit_part == PART_DRONE && !practice_mode; }
int cm_tone_hi(int k)
{
    if ((unsigned)k >= TN_COUNT) return 0;
    if (k != TN_CHAR) return 100;
    if (edit_part == PART_GROUP) return yours_kept || cm_mix() == MIX_YOURS ? MIX_YOURS : MIXES - 1;
    return edit_part == PART_PLAYERS && cm_get(CP_VOICE) == VX_NADASWARAM ? 4 : preset_max(tone_row()) + env_choice();
}

/* the PLAYERS page: the mridangam plays; the side drums' knob (0: none of them) */
static int drum_in(void)
{
    const volatile uint8_t *t = tone[TN_PLAYERS];
    return t[TN_K2] > (t[TN_CHAR] == 1 ? 50 : 0);
}
static int side_level(void)
{
    const volatile uint8_t *t = tone[TN_PLAYERS];
    int who = t[TN_CHAR], v = t[who == 4 ? TN_K4 : TN_K3];
    return (who == 1 || who == 2) && v <= 50 ? 0 : v;
}
int cm_tone_get(int k)
{
    int p = page_param(k);
    if (edit_part == PART_GROUP && k == TN_K2 && !drum_in()) return 0;
    if (p >= 0) return cm_get(p);
    if (edit_part == PART_GROUP) return k == TN_CHAR ? cm_mix() : k == TN_K3 ? side_level() : 0;
    if (k == TN_CHAR && edit_part == PART_PLAYERS && tone[TN_PLAYERS][k] == 5 && !cm_morsing()) return 0;
    if (k == TN_CHAR && env_choice()) return pr_get(PR_LINK) ? 0 : tone[TN_DRONE][k] + 1;
    return (unsigned)k < TN_COUNT ? tone[tone_row()][k] : 0;
}

void cm_tone_set(int k, int v)
{
    int hi = cm_tone_hi(k), p = page_param(k);
    if (k == TN_CHAR && env_choice()) {
        v = clampi(v, 0, hi);
        pr_set(PR_LINK, !v);
        if (!v) return;
        v--, hi--;
    }
    if (p >= 0) {
        if (edit_part == PART_GROUP && k == TN_K2 && v > 0 && !drum_in()) {      /* the mridangam comes in */
            if (tone[TN_PLAYERS][TN_CHAR] == 1) tone[TN_PLAYERS][TN_CHAR] = 2;
            tone[TN_PLAYERS][TN_K2] = 50;
            tone_dirty = 1;
        }
        cm_set(p, v);
    } else if (edit_part == PART_GROUP) {
        if (k == TN_CHAR) cm_mix_set(clampi(v, 0, hi));
        else {                            /* the side drums together, or the one the preset names */
            int who = tone[TN_PLAYERS][TN_CHAR];
            v = clampi(v, 0, hi);
            if (who == 1 || who == 2) {
                if (!v) return;
                if (!drum_in()) tone[TN_PLAYERS][TN_K2] = 0;      /* (they come in, the mridangam does not) */
                tone[TN_PLAYERS][TN_CHAR] = 0, who = 0;
            }
            if (who != 4) tone[TN_PLAYERS][TN_K3] = (uint8_t)v;
            if (who != 3) tone[TN_PLAYERS][TN_K4] = (uint8_t)v;
            tone_dirty = 1;
        }
    } else if (hi) {
        tone[tone_row()][k] = (uint8_t)clampi(v, 0, hi);
        tone_dirty = 1;
    }
}

/* who the PLAYERS row leaves in */
const char *cm_who(void)
{
    static const char *const left[2][8] = {             /* by the drums that are out: bit 0 the mridangam, 1 and 2 the others */
        {"FULL GROUP","GHATAM + KANJIRA","MRIDANGAM + KANJIRA","KANJIRA ONLY","MRIDANGAM + GHATAM","GHATAM ONLY","MRIDANGAM ONLY","NO DRUMS"},
        {"FULL GROUP","TAVIL 2 + TALAM","TAVIL + TALAM","TALAM ONLY","TWO TAVILS","TAVIL 2 ONLY","ONE TAVIL","NO DRUMS"}};
    const volatile uint8_t *t = tone[TN_PLAYERS];
    int who = t[TN_CHAR], n = cm_get(CP_VOICE) == VX_NADASWARAM, out = !drum_in();
    out |= !(t[TN_K3] > (who == 1 || who == 2 || who == 4 ? 50 : 0)) << 1 | !(t[TN_K4] > (who == 1 || who == 2 || who == 3 ? 50 : 0)) << 2;
    if (!cm_get(CP_MRIDANGAM)) out = 7;
    return !(out & 4) && cm_morsing() ? "WITH MORSING" : left[n][out];
}

const char *cm_tone_name(int k)
{
    static const char *const label[TN_VOICES][4] = {
        {"BREATH", "BRIGHT", "CHIFF", "HOLLOW"},
        {"BREATH", "BRIGHT", "NASAL", "OPEN"},
        {"BOW", "BRIGHT", "ROSIN", "BODY"},
        {"JIVARI", "PLUCK", "RING", "SIDE"},
        {"PICK", "BRIGHT", "BODY", "RING"},
        {"REED", "BORE", "BELL", "AIR"},
        [TN_MANDOLIN] = {"PICK","BRIGHT","SUSTAIN","PICKUP"},
        [TN_CHITRA] = {"SLIDE","RING","PLUCK","SUSTAIN"},
        [TN_SAX] = {"BREATH","REED","WARMTH","BELL"},
        [TN_DRONE] = {"JAWARI","PLUCK","BRIGHT","DECAY"},
        [TN_HALL] = {"WIDTH","WARMTH","DECAY","RETURN"},
        [TN_PLAYERS] = {"DRONE","DRUM","GHATAM","KANJIRA"},
        [TN_FX] = {"DRIVE","CHORUS","ECHO","AIR"},
        [TN_KEYS] = {"TOUCH","BRIGHT","BODY","RING"},
        [TN_VIOLA] = {"BOW","EDGE","ROSIN","BODY"},
        [TN_SLIDE] = {"PICK","STEEL","BODY","RING"},
        [TN_JALA] = {"STICK","GLAZE","WATER","RING"},
        [TN_HARMONIUM] = {"BELLOWS","REED","OCTAVE","AIR"},
        [TN_FUSION] = {"ATTACK","COLOUR","DEPTH","TAIL"},
        [TN_SWARA] = {"DICTION","BREATH","WARMTH","OPEN"},
        [TN_ELECTRIC] = {"BOW","PICKUP","ROSIN","WARMTH"},
        [TN_SYNTH] = {"CUTOFF","EMPHASIS","CONTOUR","FAT"}
    };
    static const char *const group[] = {"TANPURA","HALL","PLAYERS","EFFECTS"};
    if (edit_part == PART_GROUP && k < TN_COUNT) {
        int who = tone[TN_PLAYERS][TN_CHAR], n = cm_get(CP_VOICE) == VX_NADASWARAM;
        if (k == TN_CHAR) return "PLAYERS";
        if (k == TN_K3) return who == 3 ? n ? "TAVIL 2" : "GHATAM" : who == 4 ? n ? "TALAM" : "KANJIRA" : cm_two_drums() ? "GHATAM" : "SIDE DRUMS";
        if (n && k < TN_K3) return k == TN_K1 ? "OTTU" : "TAVIL";
    }
    if (page_param(k) >= 0) return cm_param(page_param(k))->name;
    int row = tone_row();
    if (row>=TN_WOMAN && row<=TN_BOY) row=TN_SWARA;
    if (row == TN_PLAYERS && k == TN_K4 && cm_morsing()) return "MORSING";
    if (row == TN_PLAYERS && cm_get(CP_VOICE) == VX_NADASWARAM && k >= TN_K1 && k <= TN_K4) {
        static const char *const temple[] = {"OTTU","TAVIL 1","TAVIL 2","TALAM"};
        return temple[k - TN_K1];
    }
    if (k == TN_CHAR)
        return row >= TN_DRONE && row <= TN_FX ? group[row - TN_DRONE] : VOICE_NAME[edit_part ? VX_VIOLIN : cm_get(CP_VOICE)];
    return (unsigned)k < TN_COUNT ? label[edit_part == PART_VIOLIN ? 2 : row][k - TN_K1] : "";
}

void cm_tone_text(int k, char *b, int len)
{
    static const char *const names[TN_VOICES][8] = {
        {"VENU", "RICH VENU", "BASS VENU", "AIRY", "WHISTLE", "HOLLOW REED", "DUET", "OLD RECORD"},
        {"MALE", "FEMALE", "LIGHT", "BOLD", "CHOIR"},
        {"CLASSIC", "CONCERT", "MELLOW", "BRISK", "FIDDLE", "PIZZICATO", "DUET", "OLD RECORD"},
        {"VEENA", "MELLOW", "METAL", "CHITRA", "HARP", "TANJORE", "DUET", "OLD RECORD"},
        {"STEEL", "FINGER", "BRIDGE", "MUTED", "SLIDE", "NYLON", "12 STRING", "OLD RECORD"},
        {"ORIGINAL", "TIMIRI", "MELLOW", "BRASSY", "CHANTER", "FROM AFAR", "DUET", "OLD RECORD"},
        [TN_MANDOLIN] = {"CONCERT","SWEET","CRYSTAL","VINTAGE","SINGING","PALM","DUET","OLD RECORD"},
        [TN_CHITRA] = {"CLASSIC","EBONY","SILK","OPEN","LYRIC","STACCATO","DUET","OLD RECORD"},
        [TN_SAX] = {"JAZZ","VELVET","WARM","BRIGHT","AIRY","GROWL","DUET","OLD RECORD"},
        [TN_DRONE] = {"CLASSIC","DEEP","BRIGHT","WARM","SOFT","RICH"},
        [TN_HALL] = {"SABHA","PRACTICE","GRAND","TEMPLE","COURT","STUDIO"},
        [TN_FX] = {"BYPASS","WARM","WIDE","ECHO","SPARKLE","CRUNCH","SLAP","DREAM"},
        [TN_KEYS] = {"GRAND","PEARL","ROOM","HAMMER","SILK","E PIANO","HONKY TONK","OLD RECORD"},
        [TN_VIOLA] = {"CONCERT","DARK","BRISK","VELVET","OPEN","PIZZICATO","DUET","OLD RECORD"},
        [TN_SLIDE] = {"LAP","STEEL","ROUND","BRIDGE","LYRIC","HAWAII","DUET","OLD RECORD"},
        [TN_JALA] = {"PORCELAIN","DEEP","CLEAR","SOFT","PEARL","WOOD","DUET","OLD RECORD"},
        [TN_HARMONIUM] = {"BHAJAN","SINGLE","DOUBLE","SOFT","OPEN","TREMOLO","DUET","OLD RECORD"},
        [TN_FUSION] = {"SILK FM","GLASS","BRASS","PULSE","ANALOG","MARIMBA","STRINGS","OLD RECORD"},
        [TN_SWARA] = {"CLEAR","MELLOW","PROJECT","SOFT","LYRIC","HUMMING","DUET","OLD RECORD"},
        [TN_ELECTRIC] = {"SILK","NIGHT","BRIGHT","VELVET","AURORA","OVERDRIVE","DUET","OLD RECORD"},
        [TN_SYNTH] = {"FAT LEAD","DEEP BASS","BRASS","WHISTLE","GROWL","PLUCK","SUPER SAW","OLD RECORD"}
    };
    if (!cm_tone_hi(k)) { put(b, len, ""); return; }
    if (edit_part == PART_GROUP) {
        if (k == TN_CHAR) put(b, len, mix_name(cm_mix()));
        else put_int(b, len, cm_tone_get(k));
        return;
    }
    int row=edit_part==PART_VIOLIN ? 2 : tone_row();
    if (row>=TN_WOMAN && row<=TN_BOY) row=TN_SWARA;
    if (k == TN_CHAR && env_choice())
        put(b, len, cm_tone_get(k) ? names[row][cm_tone_get(k) - 1] : "MY ENV");
    else if (k == TN_CHAR)
        put(b, len, row == TN_PLAYERS ? cm_who() : names[row][cm_tone_get(k)]);
    else
        put_int(b, len, cm_tone_get(k));
}

#define TONE_V15 0x314E5443u             /* CTN1 */
#define TONE_VIOLIN 0x324E5443u          /* CTN2 */
#define TONE_LEADS 0x334E5443u           /* CTN3 */
#define TONE_BACKING 0x344E5443u
#define TONE_RECITAL 0x354E5443u         /* CTN5 */
#define TONE_FAMILY 0x364E5443u          /* CTN6 */
#define TONE_MAGIC 0x394E5443u           /* CTN9 */
#define TONE_SINGERS 0x384E5443u         /* CTN8 */
#define TONE_ELECTRIC 0x374E5443u        /* CTN7 */
static uint16_t tone_sum(const cm_tones_t *t, int rows)
{
    int i, k;
    uint32_t h = 2166136261u;
    for (i = 0; i < rows; i++) {
        const uint8_t *row = i < 2 ? t->value[i] : i < TN_MANDOLIN ? t->extra[i - 2] : t->scene[i - TN_MANDOLIN];
        for (k = 0; k < TN_COUNT; k++)
            h = (h ^ row[k]) * 16777619u;
    }
    if (rows >= TN_MANDOLIN)
        for (i = 0; i < 2; i++)
            h = (h ^ t->level[i]) * 16777619u;
    return (uint16_t)(h ^ (h >> 16));
}

void cm_tone_save(cm_tones_t *t)
{
    int i, k;
    *t = (cm_tones_t){0};
    t->magic = TONE_MAGIC;
    for (i = 0; i < TN_VOICES; i++) {
        uint8_t *row = i < 2 ? t->value[i] : i < TN_MANDOLIN ? t->extra[i - 2] : t->scene[i - TN_MANDOLIN];
        for (k = 0; k < TN_COUNT; k++)
            row[k] = tone[i][k];
    }
    for (i = 0; i < 2; i++)
        t->level[i] = violin_level[i];
    t->sum = tone_sum(t, TN_VOICES);
}

void cm_tone_load(const cm_tones_t *t, int bytes)
{
    int i, k, rows = 0;
    if (t && bytes == (int)sizeof *t && t->magic == TONE_MAGIC)
        rows = TN_VOICES;
    else if (t && bytes == 140 && t->magic == TONE_SINGERS)
        rows = TN_SYNTH;
    else if (t && bytes == 124 && t->magic == TONE_ELECTRIC)
        rows = TN_WOMAN;
    else if (t && bytes == 116 && t->magic == TONE_FAMILY)
        rows = TN_SWARA;
    else if (t && bytes == 84 && t->magic == TONE_RECITAL)
        rows = TN_KEYS;
    else if (t && bytes == 48 && t->magic == TONE_BACKING)
        rows = TN_MANDOLIN;
    else if (t && bytes == 36 && t->magic == TONE_LEADS)
        rows = TN_BACKING;
    else if (t && bytes == 24 && t->magic == TONE_VIOLIN)
        rows = 3;
    else if (t && bytes == 16 && t->magic == TONE_V15)
        rows = 2;
    if (rows && t->sum != tone_sum(t, rows))
        rows = 0;
    edit_part = 0;
    for (i = 0; i < 2; i++)
        violin_level[i] = rows >= TN_MANDOLIN && t->level[i] <= 100 ? t->level[i] : 50;
    for (i = 0; i < TN_VOICES; i++) {
        const uint8_t *row = i >= rows ? 0 : i < 2 ? t->value[i] : i < TN_MANDOLIN ? t->extra[i - 2] : t->scene[i - TN_MANDOLIN];
        for (k = 0; row && k < TN_COUNT; k++)
            if (row[k] > (k == TN_CHAR ? preset_max(i) : 100))
                row = 0;
        for (k = 0; k < TN_COUNT; k++)
            tone[i][k] = row ? row[k] : k == TN_CHAR ? 0 : 50;
    }
    tone_dirty = 1;
}

static int fx_row(int voice, int i)       /* the sound's rows (-1: no backing violin) */
{
    return i == 0 ? tone_id[voice] : i > 1 ? TN_DRONE + i - 2 :
           vx_has_violin(voice) ? TN_BACKING + vx_singer(voice) : -1;
}
void cm_fx_get(int voice, uint8_t v[CM_FX])
{
    for (int i = 0; i < 6; i++)
        for (int k = 0, row = fx_row(voice, i); k < TN_COUNT; k++)
            v[i * TN_COUNT + k] = row < 0 ? 0 : tone[row][k];
    v[CM_FX - 1] = violin_level[vx_singer(voice) != 0];
}
int cm_fx_ok(int voice, const uint8_t v[CM_FX])
{
    for (int i = 0; i < 6; i++)
        for (int k = 0, row = fx_row(voice, i); k < TN_COUNT; k++)
            if (v[i * TN_COUNT + k] > (k == TN_CHAR && row >= 0 ? preset_max(row) : 100))
                return 0;
    return v[CM_FX - 1] <= 100;
}
void cm_fx_set(int voice, const uint8_t v[CM_FX])
{
    for (int i = 0; i < 6; i++)
        for (int k = 0, row = fx_row(voice, i); row >= 0 && k < TN_COUNT; k++)
            tone[row][k] = v ? v[i * TN_COUNT + k] : k == TN_CHAR ? 0 : 50;
    if (fx_row(voice, 1) >= 0)
        violin_level[vx_singer(voice) != 0] = v ? v[CM_FX - 1] : 50;
    tone_dirty = 1;
}
void cm_tone_split(cm_tones_t *usual, int voice, int own)
{
    cm_tones_t was = *usual;
    cm_tone_save(usual);
    for (int i = 0; i < 12; i++) {
        int row = fx_row(i < 6 ? voice : own, i % 6);
        for (int k = 0; row >= 0 && k < TN_COUNT; k++)
            *(row < 2 ? &usual->value[row][k] : row < TN_MANDOLIN ? &usual->extra[row - 2][k] : &usual->scene[row - TN_MANDOLIN][k]) =
                row < 2 ? was.value[row][k] : row < TN_MANDOLIN ? was.extra[row - 2][k] : was.scene[row - TN_MANDOLIN][k];
    }
    for (int i = 0, v = voice; i < 2; i++, v = own)
        if (fx_row(v, 1) >= 0) usual->level[vx_singer(v) != 0] = was.level[vx_singer(v) != 0];
    usual->sum = tone_sum(usual, TN_VOICES);
}

/* ------------------------------------------------------------------ state (render-owned) --- */
static int16_t par[CP_NPARAMS];
static int mem = MEM_KEEP;
static uint8_t playing;
static struct { uint8_t item, form, raga, tala, pct; } now_;   /* the concert's item sounding (item 0: none) */
static uint8_t closing;                  /* v13, the mangalam: 1 asked (the Auto piece's last notes still out), 2 sounding */
static uint8_t pphase;                    /* the pallavi's phase now (cm_status solo 8..10), 0 none */
static uint32_t seed = 1u;
static float sa_hz = 130.8128f;
/* tanpura: P, S, S, low S, a pause; each pluck a little early or late */
static const float TP_GAP[VX_NSTRING] = {0.95f, 0.95f, 0.95f, 1.55f};
static int tp_next;
static float tp_left;                     /* samples to the next pluck */
static uint32_t tp_rng = 12345u;
static uint32_t ml_rng = 1;                /* the tavil's phrases outside the tala (melam) */
static int ml_ph;                         /* the phrase this 4 aksharas */
static cm_status_t pub;

/* the music: the composer's events on the player's clock (composer ticks, 12 an akshara).
 * The composer plans a phrase at a time, sometimes for milliseconds (a vakra raga's tanam): on the device it runs in
 * the main loop (cm_idle), a little ahead of the clock, into a ring the render plays from; the render asks for a new
 * piece, new knobs or an answer by request. Without cm_idle (the host) the render runs it itself, one event ahead,
 * exactly as it always did. */
#define CM_BAR() __asm__ volatile("" ::: "memory")
#define EVQ 64                            /* events ahead, at most */
#define LOOK 24                           /* ticks ahead, at most (two aksharas: knobs reach the music soon) */
static comp_t comp SCORE_POOL;                       /* the producer's alone */
static struct { comp_ev_t e; uint32_t g0, tag; } evq[EVQ];   /* tag: the piece (request << 8 | the composer's own) */
static volatile uint32_t evq_w, evq_r;    /* written by the producer / the render */
static uint8_t async;                     /* 1: cm_idle composes */
static struct {
    comp_cfg_t cf;
    int voice;
    uint32_t seed, rq, cs, arq, mg, urq;  /* the piece's request, the knobs', the answer's, the mangalam's, the line's */
    int8_t motif[8];
    int nm, acc;                          /* acc: the violin accompanies (the flute lead) */
    int8_t uL[16];                        /* the player's line: swaras, half aksharas each */
    uint8_t ud[16];
    int keep, feel;                       /* MEM_*, FEEL_* */
    int uraga;                            /* the raga the line was played in */
    int un, unow;                         /* unow: its theme now (a kriti or swaram playing starts afresh on it) */
} req;
static volatile uint32_t rseq;            /* bumped after each request is written */
static uint32_t p_rq, p_cs, p_arq, p_sub, p_mg, p_urq; /* the producer's: what it has done */
#define NANS 48
static comp_ev_t ans_nx[NANS];              /* the producer's answer */
static volatile int ans_nn;
static volatile uint32_t ans_ok;          /* the answer request ans_nx answers */
static volatile int32_t clock_v;          /* the render's clock in composer ticks (tick - toff) */
static uint32_t cur_tag, cur_g0;
static uint32_t tick;                     /* the player's clock */
static float tfrac, spt;                  /* samples into this tick; samples a tick (5 s / kalam) */
static uint32_t toff;                     /* the composer's tick 0 on the clock (the tanpura sounds first) */
#define OPEN_TICKS 30                     /* the tavil's opening phrase, ending on the composer's tick 0 */
static uint8_t cfg_dirty;
static uint32_t strikes, acc_strikes;
static float phr_dyn = 1.0f;              /* the nadaswaram's phrase, soft to strong: 0.6..1 (set as each begins) */
/* the lead: one voice; the composer's, the player's keys', or the answer's */
enum { LS_NONE, LS_COMP, LS_KEYS, LS_ANSWER };
static struct lead_position {
    int8_t L;
    uint8_t src, loop, depth, anya;       /* anya: it sounds at its anya sthana */
    uint8_t sung;                         /* a sung alapana: 1 the phrase's last note, 2 before it */
    uint8_t was;                          /* the raga it began in, + 1, where the ragamalika has moved on (0: the raga now) */
    uint8_t slur;                         /* the guitar: the last quick note was picked, so this one slurs */
    gamaka_t gk;
    float pos, len;                       /* samples into the note, its length */
} ln;
static struct bow_position {
    int8_t L;
    uint8_t on,variant,was;               /* was: as the lead's */
    gamaka_t gk;
    float pos, len;
} an;                                     /* the accompanying violin's note */
static struct delayed_bow { comp_ev_t e; float wait; } apend[4];   /* its notes due, each waiting out ACC_LAG */
static int apn;
static void acc_stop(void);
static void mg_sound(void);
/* keys: held in the order pressed; the motif played since the lead last spoke; the answer */
#define NHELD 32
static int8_t held[NHELD];
static int nheld;
static int8_t motif[16];
static uint32_t motif_at[17];             /* each swara's tick; [nmotif]: the last let go */
static int nmotif;
static comp_ev_t ans[NANS];
static int ans_n, ans_i;
static uint32_t ans_t0, ans_due;          /* ans_due: the tick the answer starts (0: none due) */
/* a black key: one of the raga's six prayogas, or its arohana or avarohana, played by the lead in half aksharas */
static int8_t phr_L[RAGA_MAXPH];
static int phr_n, phr_i;
static float phr_wait;                    /* samples to the next swara */

static float tp_jitter(void)
{
    tp_rng = tp_rng * 1664525u + 1013904223u;
    return 1.0f + 0.04f * ((float)(tp_rng >> 8) * (1.0f / 16777216.0f) - 0.5f);
}

static const raga_t *R(void);
static int T(void) { return now_.item && closing != 2 ? now_.tala : par[CP_TALA]; }
static int kalam_of(int k)
{
    return closing == 2 ? comp_pace(k, CF_MANGALAM, 100) : now_.item ? comp_pace(k, now_.form, now_.pct) : k;
}
static int kalam_now(void) { return kalam_of(par[CP_KALAM]); }
static void sympathetic(void)
{
    if (par[CP_VOICE] != VX_CHITRAVINA) return;
    const raga_t *g = R();
    for (int i = 0; i < 7; i++)
        vx_resonance(i, sa_hz * fm_exp2f(raga_cents(g, i) / 1200.0f));
}

static int company(void)                  /* who sits beside the lead, for comp_accompany */
{
    int v = par[CP_VOICE], two = cm_two_drums();
    int violin = vx_has_violin(v) && violin_level[vx_singer(v)];      /* (silenced: no turns to wait through) */
    return (violin ? two ? 3 : 1 : v == VX_NADASWARAM ? 2 : 0) | cm_morsing() << 2 |
           ((par[CP_MRIDANGAM] ? vx_muted() & 7 : 7) | two << 2) << 3;
}

int cm_absent(void)
{
    return vx_muted() | (cm_get(CP_MRIDANGAM) ? 0 : 7) | cm_two_drums() << 2 | !cm_get(CP_TANPURA) << 3 |
           (cm_has_violin() && !cm_violin_level()) << 4;
}

static void apply_tone(void)
{
    int v = par[CP_VOICE], id = tone_id[v], i;
    float t[4];
    tone_dirty = 0;
    sympathetic();
    for (i = 0; i < 4; i++)
        t[i] = (float)(tone[id][TN_K1 + i] - 50) * 0.02f;
    vx_tone(v, tone[id][TN_CHAR], t);
    for (int row = TN_DRONE; row <= TN_FX; row++) {
        for (i = 0; i < 4; i++)
            t[i] = (float)(tone[row][TN_K1 + i] - 50) * 0.02f;
        vx_scene(row - TN_DRONE, tone[row][TN_CHAR], t);
    }
    if (req.acc != company())
        cfg_dirty = 1;                    /* (a player comes, goes or is muted) */
    if (vx_has_violin(v)) {
        int row = TN_BACKING + vx_singer(v);
        for (i = 0; i < 4; i++)
            t[i] = (float)(tone[row][TN_K1 + i] - 50) * 0.02f;
        vx_backing(tone[row][TN_CHAR], t, violin_level[vx_singer(v)]);
    }
}

static void apply(int p)
{
    switch (p) {
    case CP_SRUTI:
        sa_hz = 130.8128f * fm_exp2f((float)par[CP_SRUTI] * (1.0f / 12.0f));
        vx_sruti(sa_hz);
        sympathetic();
        break;
    case CP_VOICE:
        vx_lead(par[CP_VOICE]);
        apply_tone();
        vx_temple(par[CP_VOICE] == VX_NADASWARAM);     /* the nadaswaram comes with its periya melam */
        vx_lead_off();                    /* (the knob past its end: the same voice, its note let go too) */
        ln.src = LS_NONE;
        acc_stop();                       /* (the violin: the flute's only) */
        cfg_dirty = 1;
        req.voice = par[CP_VOICE];        /* (heard at once, asked for or not) */
        CM_BAR();
        rseq++;
        break;
    case CP_KALAM:
        spt = VX_SR * 5.0f / (float)kalam_now();
        cfg_dirty = 1;
        break;
    case CP_RAGA: {                       /* the drone: Pa, or the raga's Ma where it has no Pa (Hindolam) */
        const raga_t *g = R();
        float first = 0.75f, ma = 0.0f;
        int i, pa = 0;
        for (i = 0; i < g->n; i++) {
            pa |= g->sthana[i] == S_PA;
            if (g->sthana[i] == S_M1 || g->sthana[i] == S_M2)
                ma = g->sthana[i] == S_M1 ? 2.0f / 3.0f : 45.0f / 64.0f;
        }
        if (!pa && ma > 0.0f)
            first = ma;
        vx_tanpura_first(first);
        sympathetic();
        cfg_dirty = 1;
        break;
    }
    case CP_TALA: case CP_STAGE: case CP_GAMAKA:
        cfg_dirty = 1;
        break;
    case CP_TANPURA: case CP_MRIDANGAM: case CP_LEAD: case CP_REVERB:
        if (req.acc != company()) cfg_dirty = 1;      /* (the drums at 0: no solo to wait through) */
        vx_levels((float)par[CP_TANPURA] * 0.01f, (float)par[CP_MRIDANGAM] * 0.01f, (float)par[CP_LEAD] * 0.01f,
                  (float)par[CP_REVERB] * 0.01f);
        break;
    default:
        break;
    }
}

static const raga_t *R(void) { return raga_get(school_id>=0 ? school_id : closing == 2 ? RAGA_MADHYAMAVATI : now_.item ? now_.raga : par[CP_RAGA]); }   /* (the mangalam's: Madhyamavati) */

/* the nadaswaram's held note shaded by the lips (masters: pitch sd ~15 c inside a long note, span 40-56 c; v10: 5 c):
 * two slow swells of pitch over the note's held part; Sa and Pa too (masters: sd 11-18 c there), never a kampita */
static float lead_shade(float t)
{
    const raga_t *g = R();
    int st = g->sthana[raga_note(g, ln.L)];
    float a, s;
    if (par[CP_VOICE] != VX_NADASWARAM || ln.src == LS_KEYS || ln.len < 0.5f * VX_SR || ln.gk.n > 3 || t < 0.25f)
        return 0.0f;
    a = (st == S_SA || st == S_PA ? 24.0f : 34.0f) * fm_minf((t - 0.25f) * 5.0f, 1.0f);
    s = ln.pos * (1.0f / VX_SR);
    return a * (0.6f * fm_sin_turns(0.9f * s + 0.13f * (float)ln.L) + 0.4f * fm_sin_turns(2.3f * s + 0.37f * (float)ln.L));
}

static float lead_cents(void)             /* the lead's pitch now, cents above Sa: the anchor bent by its gamaka */
{
    float t = ln.len > 0.0f ? ln.pos / ln.len : 1.0f;
    if (ln.loop)
        t -= (float)(int)t;               /* (a held kampita keeps shaking) */
    else if (t > 1.0f)
        t = 1.0f;
    const raga_t *g = ln.was ? raga_get(ln.was - 1) : R();
    float anchor = ln.anya ? raga_anya_cents(g, ln.L) : raga_cents(g, ln.L);
    if (par[CP_VOICE] == VX_HARMONIUM) return anchor;
    return anchor + raga_gamaka_at(&ln.gk, t) + lead_shade(t);
}

static float lead_hz(void)
{
    float c = lead_cents()+drill_pitch;
    pub.melody_cents=(int16_t)c;
    int v=par[CP_VOICE];
    int upper=v == VX_FLUTE || v==VX_NADASWARAM || (v>=VX_SWARA_WOMAN && v<=VX_SWARA_BOY);
    return sa_hz * fm_exp2f(c * (1.0f / 1200.0f)) * (upper ? 2.0f : 1.0f);
}

/* the nadaswaram's swooping glide [docs/V11_NADASWARAM_IDIOM.md]: a plain note's approach (the contour's first move)
 * drawn out to 45 % of the note, at most 250 ms; the pitches it joins are the raga's, only the time between moves */
static void swoop(gamaka_t *k, float ms)
{
    float t1, t2, f;
    int i;
    if (k->n < 2 || k->n > 3 || k->c[0] == k->c[1])
        return;
    t1 = k->t[1];
    t2 = fm_minf(0.45f, 250.0f / ms);
    if (t2 <= t1 || t1 >= 1.0f)
        return;
    f = (1.0f - t2) / (1.0f - t1);
    for (i = 1; i < k->n; i++)
        k->t[i] = 1.0f - (1.0f - k->t[i]) * f;
}

/* a note of the lead: L between prev and next, len samples (keys: two seconds, its gamaka repeating if it shakes) */
static float ev_len(const comp_ev_t *e) { return ((float)e->dur + (e->half & 2 ? 0.5f : 0.0f)) * spt; }
static int syl;                           /* (v14) the singer's syllable for the next note: its swara's letter, or 0 */
static int alapana;                       /* the next note is an alapana's, a singer's: its syllable, '*' aa, '-' joined;
                                           * or a tanam note's, tanam set */
static int tanam;

/* A sung alapana: mostly aa on one breath; ta, da, ri or na where a phrase opens, a swara repeats or a note
 * is leaned on, never crowded [docs/VOCAL.md]. '*': aa, begun anew; '-': joined to the note before. */
static struct sung_at { uint32_t rng, last, from; } sung_at;      /* the singer's own dice (the music does not change), the last syllable, the first note on this breath */
static int alapana_syll(const comp_ev_t *e)
{
    uint32_t rng = sung_at.rng;
    int pick, ms = (int)(ev_len(e) * (1000.0f / VX_SR));
    float since = (float)(tick - sung_at.last) * spt * (1.0f / VX_SR);
    rng = (rng ^ (e->at * 2654435761u)) * 1664525u + 1013904223u;
    sung_at.rng = rng;
    pick = (int)(rng >> 25);              /* 0..127 */
    if (e->prev == RAGA_NONE) {
        sung_at.last = tick;
        return pick < 36 ? '*' : pick < 72 ? 't' : pick < 104 ? 'h' : 'd';
    }
    if (e->prev != e->L && (ms < 200 || since < 0.9f || pick >= (ms > 400 ? 88 : 56)))
        return '-';
    sung_at.last = tick;
    pick = (int)(rng >> 18 & 127);
    return pick < 62 ? 'h' : pick < 94 ? 'd' : pick < 112 && ms >= 200 && ms < 700 ? 'R' : 't';
}

/* A line of a kriti or a pallavi, a singer's: the open aa, for want of words, carried from note to note. A breath is
 * taken out of a held swara's end, where the line ends or 4 s after the last one; after 8 s without a held swara, a
 * quicker one out of a shorter swara [docs/VOCAL.md]. Returns that time. */
static float song_breath(const comp_ev_t *e)
{
    float len = ev_len(e) * (1.0f / VX_SR), sung;
    if (ln.src == LS_NONE)
        sung_at.from = tick;
    sung = (float)(tick - sung_at.from) * spt * (1.0f / VX_SR) + len;
    if (len >= 0.9f && (e->next == RAGA_NONE || sung >= 4.0f))
        return 0.42f * VX_SR;
    return len >= 0.45f && sung >= 8.0f ? 0.22f * VX_SR : 0.0f;
}

static void lead_note(int L, int prev, int next, float len, float vel, int depth, int src, int artic, int anya)
{
    const raga_t *g = R();
    int ms = (int)(len * (1000.0f / VX_SR)), gk = g->gamaka[raga_note(g, L)];
    float from = ln.src != LS_NONE ? lead_cents() : -1e9f;   /* (joined to where the last ended; no prev: unused) */
    ln.was = 0;
    if (raga_variant(g,prev,L,next)) anya=RAGA_AS;
    if (anya == RAGA_AS || anya == RAGA_AN)
        depth = 0;                        /* (the anya swara and its neighbours plain: raga_anya) */
    /* Keyed reeds and bowls speak at fixed swaras. Over the GAMAKA knob's middle a
     * bowl's water is stirred, and the pitch leans a little. */
    if (par[CP_VOICE] == VX_HARMONIUM || (par[CP_VOICE] == VX_JALA && depth <= 50)) {
        prev = RAGA_NONE;
        depth = 0;
    } else if (par[CP_VOICE] == VX_JALA)
        depth = (depth-50)*(depth-50)/50;
    if (par[CP_VOICE] == VX_KEYS) {
        /* Every swara is struck, at its own pitch; the wheel shakes it after. Only in a slow phrase does the wheel carry one
         * stroke on to a next swara, and no further than its two semitones. */
        artic |= src == LS_KEYS || ms < 300 || ln.slur || fm_fabsf(from - raga_cents(g, L)) > 200.0f;
        ln.slur = (uint8_t)!(artic || ln.src == LS_NONE || L == ln.L);
        if (!ln.slur && ln.src != LS_NONE)
            from = raga_cents(g, L);
        artic = !ln.slur;
    }
    float beat=school_id>=0 ? school_duration*school_speed : 12.0f*spt;
    raga_gamaka_join(g, prev, from, L, next, ms < 1 ? 1 : ms, depth,
                     src == LS_KEYS ? 0 : (int)(beat * (1000.0f / VX_SR)), &ln.gk);   /* (a held key: free time) */
    if (par[CP_VOICE] == VX_NADASWARAM && src != LS_KEYS)
        swoop(&ln.gk, (float)(ms < 1 ? 1 : ms));
    /* Stretch the approach without moving the swara or extending the note. */
    if (par[CP_VOICE] == VX_CHITRAVINA && ln.gk.n >= 3 && ln.gk.c[0] != ln.gk.c[1]) {
        float slide = (tone[TN_CHITRA][TN_K1]-50)*.012f;
        ln.gk.t[1] = fm_minf(ln.gk.t[1]*(1+slide),.95f*ln.gk.t[2]);
    }
    ln.sung = (uint8_t)(alapana ? next == RAGA_NONE ? 1 : 2 : 0);
    if (alapana == '-' && ln.src == LS_NONE)
        alapana = '*';
    artic |= ln.src == LS_NONE || L == ln.L || par[CP_VOICE] == VX_VEENA ||
             par[CP_VOICE] == VX_JALA || par[CP_VOICE] == VX_HARMONIUM;
    if (par[CP_VOICE] == VX_MANDOLIN || par[CP_VOICE] == VX_CHITRAVINA || par[CP_VOICE] == VX_SLIDE) {
        /* Renew string energy at a phrase accent or after a run of slides. */
        int limit = par[CP_VOICE] == VX_MANDOLIN ? 2 : 4;
        artic |= ln.slur >= limit;
        ln.slur = artic ? 0 : ln.slur + 1;
    }
    if (par[CP_VOICE] == VX_GUITAR) {    /* quick swaras in pairs: the pick sounds the first, the left hand the second
                                          * (a slide, hammer-on or pull-off, as Carnatic guitarists do) */
        artic |= ms >= 140 || !ln.slur;
        ln.slur = (uint8_t)(artic && ms < 140);
    }
    if (par[CP_VOICE] == VX_SYNTH) {     /* each swara opens the filter anew while the pitch glides into it; in the alapana
                                          * the longer ones only, in quick runs every second one (docs/SYNTH.md) */
        artic |= src == LS_KEYS || ms >= (pub.stage == ST_ALAPANA ? 320 : 130) || (pub.stage != ST_ALAPANA && !ln.slur);
        ln.slur = (uint8_t)(artic && ms < 130);
    }
    if (prev == RAGA_NONE && src != LS_KEYS)   /* a phrase begins: soft or strong (a hash of the notes played) */
        phr_dyn = 0.6f + 0.4f * (float)((strikes * 2654435761u) >> 24) * (1.0f / 255.0f);
    ln.L = (int8_t)L;
    ln.anya = (uint8_t)(anya == RAGA_AS);
    ln.src = (uint8_t)src;
    ln.depth = (uint8_t)depth;
    ln.loop = src == LS_KEYS && (gk == GK_KU || gk == GK_KL || gk == GK_MV);
    ln.pos = 0.0f;
    ln.len = len;
    if (vx_singer(par[CP_VOICE])) {
        vx_swara_length(ms);
        if (src==LS_KEYS || (src==LS_ANSWER && pub.stage==ST_SWARAM)) syl=raga_swara_name(g,L)[0];
    }
    artic |= syl != 0;                    /* (a swara sung: each its syllable) */
    if (artic) {
        vx_lead_syll(syl);
        if (alapana && tanam) vx_tanam_syll(alapana == '*' ? 'a' : alapana, tanam > 1 ? 1.0f : 0.0f);
        else if (alapana) vx_alapana_syll(alapana == '*' ? 0 : alapana);
        pub.syl=(uint8_t)syl;
        if (syl) pub.syls++;
        if (src==LS_KEYS || src==LS_ANSWER) syl=0;
        if (par[CP_VOICE] == VX_JALA) {   /* a quarter, half or eighth of the akshara, whichever is 0.13-0.26 s */
            float pulse = 3.0f*spt;
            while (pulse > .26f*VX_SR) pulse *= .5f;
            while (pulse < .13f*VX_SR) pulse *= 2.0f;
            vx_lead_roll(pulse, len);
        }
        vx_lead_on(lead_hz(), vel);
        if (pub.syl && next != RAGA_NONE && src != LS_KEYS) vx_swara_next(raga_swara_name(g, next)[0]);
        strikes++;
    }
    else {
        vx_lead_pitch(lead_hz());          /* (a slur: the bow, the breath carry on) */
        vx_lead_joined();
        if (alapana) vx_alapana_join(tanam || ms < 200 ? 0.8f : 0.35f);
    }
}

/* the nadaswaram's karvai (a note of 0.5 s or more): blown in soft, swelling to full by 60 %, easing at its end
 * ("soft and strong phraseology", "long karvai-s": docs/V11_NADASWARAM_IDIOM.md); the pitch is the raga's */
static float lead_breath(void)
{
    float t = ln.len > 0.0f ? ln.pos / ln.len : 1.0f;
    if (ln.sung) {                        /* a phrase on one breath: long notes swell a little, the last one fades */
        float u = fm_minf(t, 1.0f), s = ln.len > 0.4f * VX_SR ? 4.0f * u * (1.0f - u) : 0.0f;
        return (0.55f + 0.45f * phr_dyn) * (0.82f + 0.18f * s) * (ln.sung == 1 ? 1.0f - 0.35f * u * u : 1.0f);
    }
    if (ln.src == LS_KEYS)
        return 1.0f;
    if (ln.len < 0.5f * VX_SR)
        return phr_dyn;
    if (t < 0.6f) {
        t *= 1.0f / 0.6f;
        return phr_dyn * (0.5f + 0.5f * t * t * (3.0f - 2.0f * t));
    }
    return phr_dyn * (t > 0.85f ? 1.0f - fm_minf(t - 0.85f, 0.15f) : 1.0f);
}

static void lead_stop(void)
{
    if (ln.src != LS_NONE)
        vx_lead_off();
    ln.src = LS_NONE;
}

/* the accompanying violin (v8): the composer's acc notes, each started ACC_LAG after its tick, at the swaras' own
 * pitch (the lead violin's: an octave under the flute's) */
#define ACC_LAG (0.05f * VX_SR)           /* measured: the violin 0.05 s behind in the song [docs/VIOLIN_RESEARCH.md] */
static float acc_cents(void)
{
    float t = an.len > 0.0f ? fm_minf(an.pos / an.len, 1.0f) : 1.0f;
    const raga_t *g = an.was ? raga_get(an.was - 1) : R();
    return (an.variant?raga_anya_cents(g,an.L):raga_cents(g, an.L)) + raga_gamaka_at(&an.gk, t);
}
static float acc_hz(void)                 /* (the second nadaswaram: the lead's own octave) */
{
    return sa_hz * fm_exp2f(acc_cents() * (1.0f / 1200.0f)) * (par[CP_VOICE] == VX_NADASWARAM ? 2.0f : 1.0f);
}
static void acc_note(const comp_ev_t *e)
{
    const raga_t *g = R();
    float len = ev_len(e), from = an.on ? acc_cents() : -1e9f;
    an.was = 0;
    an.variant=raga_variant(g,e->prev,e->L,e->next);
    int depth = an.variant || e->anya == RAGA_AS || e->anya == RAGA_AN ? 0 : e->depth;   /* (plain where the lead is: raga_anya) */
    int ms = (int)(len * (1000.0f / VX_SR)), artic = !an.on || e->prev == RAGA_NONE || e->accent || e->L == an.L;
    raga_gamaka_join(g, e->prev, from, e->L, e->next, ms < 1 ? 1 : ms, depth,
                     (int)(12.0f * spt * (1000.0f / VX_SR)), &an.gk);
    an.L = e->L;
    an.pos = 0.0f;
    an.len = len;
    an.on = 1;
    if (artic) {
        vx_acc_on(acc_hz(), (float)e->vel * (1.0f / 127.0f));
        acc_strikes++;
    }
    else
        vx_acc_pitch(acc_hz());
}
static void acc_stop(void)
{
    if (an.on)
        vx_acc_off();
    an.on = 0;
    apn = 0;
}

static void key_note(int L, int prev)
{
    int attack = prev == RAGA_NONE || par[CP_VOICE] < VX_MANDOLIN;
    lead_note(L, prev, RAGA_NONE, 2.0f * VX_SR, 0.85f, par[CP_GAMAKA], LS_KEYS, attack, 0);
}

static void answer_after(void);
static int counts(void), listens(void);
static int phr_heard;                     /* the lead listens to this phrase */
static void phrase_start(int i)
{
    const raga_t *g = R();
    phr_n = i < RAGA_NPRAY ? raga_prayoga(g, i, phr_L, RAGA_MAXPH) : raga_scale(g, i - RAGA_NPRAY, phr_L, RAGA_MAXPH);
    phr_i = 0;
    phr_wait = 0.0f;
    nheld = 0;
    phr_heard = listens();
    if (!counts())
        return;
    ans_n = ans_i = 0;                    /* (an answer due or playing gives way, as to a key) */
    ans_due = 0;
}

static void phrase_tick(int n)            /* (in the render: each swara at its time, the last held) */
{
    float half = (float)(TALA_TPA / 2) * spt;
    if (!phr_n || (phr_wait -= (float)n) > 0.0f)
        return;
    if (phr_i >= phr_n) {                 /* the last swara's time over: the lead free again */
        phr_n = phr_i = 0;
        if (ln.src == LS_KEYS && !nheld)
            lead_stop();
        if (!phr_heard)
            return;
        motif_at[nmotif] = tick;
        answer_after();
        return;
    }
    int L = phr_L[phr_i], last = phr_i == phr_n - 1;
    float len = last ? 3.0f * half : half;
    lead_note(L, phr_i ? phr_L[phr_i - 1] : RAGA_NONE, last ? RAGA_NONE : phr_L[phr_i + 1], len, phr_i ? 0.8f : 0.9f,
              par[CP_GAMAKA], LS_KEYS, phr_i == 0, 0);
    if (playing && phr_heard && nmotif < 16)   /* (the lead hears it as it would the keys) */
        motif_at[nmotif] = tick, motif[nmotif++] = (int8_t)L;
    phr_wait += len;
    phr_i++;
}

/* the raga's saved line (the main loop's, as take): the theme each time that raga starts */
static struct kept_line { int8_t L[CM_LINE]; uint8_t d[CM_LINE]; int n, raga; uint8_t fresh; } kept;
static uint32_t gone;                     /* the last line of the player's let go (its urq) */

/* What the composer is given: the settings, and what is asked with them. One value, so that a song can keep it (song.h). */
enum { G_STAGE, G_RAGA, G_TALA, G_KALAM, G_GAMAKA, G_VOICE, G_ACC, G_KEEP, G_N };
enum { A_PIECE = 1, A_ANSWER = 2, A_CLOSE = 4, A_LINE = 8, A_KNOBS = 16, A_KEPT = 32 };   /* A_KEPT: in a song's log only */
typedef struct {
    uint8_t what, v[G_N];
    uint32_t seed;
    int nm, un, unow, uraga;
    int8_t mo[8], uL[CM_LINE];
    uint8_t ud[CM_LINE];
} ask_t;

static void give(ask_t *a)                /* the producer: the requests, in order (a piece, the knobs, a line, an answer) */
{
    comp_cfg_t cf = {a->v[G_STAGE], a->v[G_RAGA], a->v[G_TALA], a->v[G_KALAM], a->v[G_GAMAKA]};
    int keep = a->v[G_KEEP] & 3, acc = a->v[G_ACC], voice = a->v[G_VOICE];
    comp_feel(&comp, a->v[G_KEEP] >> 2);
    comp.user_keep = keep == MEM_1 ? 1 : keep == MEM_3 ? 3 : 0;
    if (keep == MEM_OFF)
        comp.user.n = 0;
    if (kept.fresh && (kept.raga < 0 || kept.raga == cf.raga)) {   /* the raga turned to: its saved line; or a line let go */
        comp_adopt(&comp, kept.L, kept.d, keep == MEM_OFF ? 0 : kept.n, kept.raga);
        kept.fresh = 0;
        gone = p_urq;
        a->what &= (uint8_t)~A_LINE;
    }
    if (a->what & A_PIECE) {              /* a piece afresh (the player's line forgotten) */
        static comp_evening_t e;
        int k = comp.user_keep;
        comp_evening(&comp, &e);
        comp_fresh(&comp, &e);
        comp.user_keep = k;
        int mine = keep != MEM_OFF && kept.n && kept.raga == cf.raga;   /* (the raga's saved line stays) */
        comp_adopt(&comp, kept.L, kept.d, mine ? kept.n : 0, cf.raga);
        gone = p_urq;
        comp_init(&comp, a->seed);
        comp_accompany(&comp, acc), comp_voice(&comp, voice);       /* (before the stage is planned: the violin's turns are in its plan) */
        comp_config(&comp, &cf);
        p_sub = 0;
        a->what &= A_ANSWER;              /* (a piece afresh: no line, no mangalam asked before it) */
    } else if (a->what & A_KNOBS) {       /* the knobs; a new stage, raga or tala in tala starts afresh */
        if (comp_config(&comp, &cf)) {
            int main_ = comp.form == CF_MAIN;     /* (the raga knob in a concert: its main piece) */
            comp_init(&comp, a->seed);
            comp_accompany(&comp, acc), comp_voice(&comp, voice);
            if (main_)
                comp.form = CF_MAIN, comp.ask.raga = RAGA_N;
            comp_config(&comp, &cf);
            p_sub++;
        }
    }
    if (a->what & A_LINE) {               /* the player's line: the next theme, or the piece afresh on it now */
        comp_adopt(&comp, a->uL, a->ud, a->un, a->uraga);
        if (a->unow) {
            comp_init(&comp, a->seed);
            comp_accompany(&comp, acc), comp_voice(&comp, voice);
            comp_config(&comp, &cf);
            p_sub++;
        }
    }
    if (a->what & A_CLOSE) {              /* the mangalam: the composer afresh, the close its only piece */
        comp_init(&comp, a->seed);
        comp_accompany(&comp, acc), comp_voice(&comp, voice);
        if (cf.stage >= CS_CONCERT)
            cf.stage = CS_AUTO;           /* (no concert planned: its varnam would count as sung) */
        comp_config(&comp, &cf);
        comp_mangalam(&comp);
        p_sub++;
    }
    comp_accompany(&comp, acc), comp_voice(&comp, voice);
    if (a->what & A_ANSWER) {
        ans_nn = comp_develop(&comp, a->mo, a->nm, ans_nx, NANS);
        CM_BAR();
        ans_ok = p_arq;
    }
}

static uint32_t made;                     /* the producer's events, ever */
static void song_took(const ask_t *a);
static void take(void)                    /* the producer: what the render asks for now */
{
    uint32_t s, rq, cs, arq, mg, urq;
    ask_t a;
    int i;
    do {                                  /* (a consistent copy: the render may write between) */
        s = rseq;
        CM_BAR();
        a.v[G_STAGE] = (uint8_t)req.cf.stage, a.v[G_RAGA] = (uint8_t)req.cf.raga, a.v[G_TALA] = (uint8_t)req.cf.tala;
        a.v[G_KALAM] = (uint8_t)req.cf.kalam, a.v[G_GAMAKA] = (uint8_t)req.cf.gamaka;
        a.v[G_VOICE] = (uint8_t)req.voice, a.v[G_ACC] = (uint8_t)req.acc, a.v[G_KEEP] = (uint8_t)(req.keep | req.feel << 2);   /* (one byte: a song's log has eight) */
        a.seed = req.seed, rq = req.rq, cs = req.cs, arq = req.arq, mg = req.mg, a.nm = req.nm;
        urq = req.urq, a.un = req.un, a.unow = req.unow, a.uraga = req.uraga;
        for (i = 0; i < CM_LINE; i++)
            a.uL[i] = req.uL[i], a.ud[i] = req.ud[i];
        for (i = 0; i < 8; i++)
            a.mo[i] = req.motif[i];
        CM_BAR();
    } while (s != rseq);
    a.what = (uint8_t)((rq != p_rq ? A_PIECE : 0) | (cs != p_cs ? A_KNOBS : 0) | (urq != p_urq ? A_LINE : 0) |
                       (mg != p_mg ? A_CLOSE : 0) | (arq != p_arq ? A_ANSWER : 0));
    p_rq = rq, p_cs = cs, p_urq = urq, p_mg = mg, p_arq = arq;
    song_took(&a);
    give(&a);
}

static void produce(void)                 /* the producer: the composer's next event into the ring */
{
    uint32_t w = evq_w;
    comp_next(&comp, &evq[w % EVQ].e);
    made++;
    evq[w % EVQ].g0 = comp.g0;
    evq[w % EVQ].tag = p_rq << 8 | (p_sub & 0xFFu);
    CM_BAR();
    evq_w = w + 1u;
}

static int song_exact(void), song_plays(void);
static volatile uint8_t idling;           /* cm_idle is at work: the composer is between two notes */
static void song_loop(void), song_compose(void), song_swap(int in), song_loose(void);
static void idle(void)
{
    uint32_t tag;
    song_loop();
    if (song_exact()) {
        song_compose();
        return;
    }
    if (!song_plays())
        song_swap(0);
    else
        song_loose();
    take();
    tag = p_rq << 8 | (p_sub & 0xFFu);
    while (p_rq && playing && evq_w - evq_r < EVQ) {
        uint32_t w = evq_w;
        if (w != evq_r && evq[(w - 1u) % EVQ].tag == tag && (int32_t)evq[(w - 1u) % EVQ].e.at > clock_v + LOOK)
            break;                        /* (far enough ahead) */
        produce();
    }
}

void cm_idle(void)
{
    async = idling = 1;
    CM_BAR();
    idle();
    CM_BAR();
    idling = 0;
}

static int handed;                        /* the lead has the violin's notes */
static void now_set(int item, int form, int raga, int tala, int pct)   /* the concert's item: its raga, its drone, its pace */
{
    uint8_t dirty = cfg_dirty;
    if (!item && !now_.item)
        return;
    now_.item = (uint8_t)item, now_.form = (uint8_t)form, now_.raga = (uint8_t)raga, now_.tala = (uint8_t)tala;
    now_.pct = (uint8_t)pct;
    apply(CP_KALAM);
    apply(CP_RAGA);
    cfg_dirty = dirty;                    /* (no knob turned) */
}

static void clock_reset(void)             /* the player's side of a piece afresh: from tick 0 */
{
    now_set(0, 0, 0, 0, 100);
    tick = toff = 0;
    tfrac = 0.0f;
    ans_n = ans_i = 0;
    ans_due = 0;
    if (ln.src == LS_COMP || ln.src == LS_ANSWER)
        lead_stop();
    acc_stop();
}

static volatile uint8_t feel;             /* FEEL_*: the concerts' (the main loop's; heard from the next one) */
void cm_feel(int f) { feel = (uint8_t)clampi(f, 0, FEEL_N - 1); }
int cm_feel_get(void) { return feel; }
static void request(int restart)          /* the knobs (and a piece afresh) to the producer */
{
    req.cf.stage = par[CP_STAGE], req.cf.raga = par[CP_RAGA], req.cf.tala = par[CP_TALA];
    req.cf.kalam = par[CP_KALAM], req.cf.gamaka = par[CP_GAMAKA];
    req.acc = company();
    req.voice = par[CP_VOICE];
    req.seed = seed;
    req.keep = mem, req.feel = feel;
    if (restart)
        req.rq++;
    else
        req.cs++;
    CM_BAR();
    rseq++;
    if (!async)
        take();                           /* (the host: at once, as before) */
}

static void music_start(void)             /* a piece afresh: the composer from tick 0, after the tanpura's start */
{
    request(1);
    clock_reset();
    cur_tag = req.rq << 8;
    evq_r = evq_w;                        /* (the old piece's events: gone; any still being written are tagged old) */
}

static void music_config(void)            /* the knobs reach the composer; a new stage or raga starts afresh */
{
    cfg_dirty = 0;
    if (!playing || closing)
        return;                           /* (the mangalam's: the knobs wait for the next piece) */
    request(0);
    if (!async && (p_rq << 8 | (p_sub & 0xFFu)) != cur_tag) {   /* (the host: restarted at once, as before) */
        clock_reset();
        cur_tag = p_rq << 8 | (p_sub & 0xFFu);
        evq_r = evq_w;
    }
}

static int song_waits(uint32_t tag), song_due(void);
static void song_reset(int sub);
static comp_ev_t *peek(void)              /* the next event of this piece, or NULL (the producer is behind) */
{
    for (;;) {
        uint32_t r = evq_r, nw;
        if (r == evq_w) {
            if (async)
                return 0;
            produce();                    /* (the host: one event ahead, as before) */
            continue;
        }
        CM_BAR();
        nw = evq[(evq_w - 1u) % EVQ].tag;
        if (song_exact() && evq[r % EVQ].tag >> 8 == (req.rq & 0xFFFFFFu)) {     /* (a song: it changes when it changed) */
            if (song_waits(evq[r % EVQ].tag)) {
                if (evq[r % EVQ].tag == cur_tag && !song_due()) {
                    cur_g0 = evq[r % EVQ].g0;
                    return &evq[r % EVQ].e;
                }
                if (!song_due())
                    return 0;
                evq_r = r + 1u;
                continue;
            }
            nw = evq[r % EVQ].tag;
        }
        if ((evq[r % EVQ].tag >> 8) != (req.rq & 0xFFFFFFu) ||
            (nw != evq[r % EVQ].tag && (nw >> 8) == (evq[r % EVQ].tag >> 8))) {
            evq_r = r + 1u;               /* (an old piece's) */
            continue;
        }
        if (evq[r % EVQ].tag != cur_tag) {   /* the composer started afresh by itself (a new tala, in tala; the
                                              * mangalam, the knobs held while it is asked) */
            clock_reset();
            cur_tag = evq[r % EVQ].tag;
            song_reset((int)(cur_tag & 0xFFu));
            if (closing == 1)
                mg_sound();
        }
        cur_g0 = evq[r % EVQ].g0;
        return &evq[r % EVQ].e;
    }
}

static int counts(void), listens(void);
static void key(int L, int on)            /* L: a ladder position */
{
    int i, j, at = clampi(L, RAGA_LMIN(R()), RAGA_LMAX(R()));   /* (held as pressed: the raga may turn before it is let go) */
    for (i = 0; i < nheld && held[i] != L; i++)
        ;
    if (on) {
        if (i < nheld || nheld >= NHELD)  /* (already down; or more keys than fingers) */
            return;
        phr_n = phr_i = 0;                /* (a key ends a phrase playing) */
        held[nheld++] = (int8_t)L;
        key_note(at, ln.src == LS_KEYS ? ln.L : RAGA_NONE);
        if (playing && counts()) {        /* the lead listens: the motif grows, an answer waits */
            if (listens() && nmotif < 16)
                motif_at[nmotif] = tick, motif[nmotif++] = ln.L;
            ans_n = ans_i = 0;
            ans_due = 0;
        }
        return;
    }
    if (i == nheld)
        return;
    for (j = i; j + 1 < nheld; j++)
        held[j] = held[j + 1];
    nheld--;
    if (ln.src != LS_KEYS)
        return;
    if (nheld) {                          /* back to a key still held */
        if (i == nheld)
            key_note(clampi(held[nheld - 1], RAGA_LMIN(R()), RAGA_LMAX(R())), ln.L);
        return;
    }
    lead_stop();
    if (!listens())
        return;
    motif_at[nmotif] = tick;
    answer_after();
}

static int line_stage(void) { return !closing && mem != MEM_OFF && (par[CP_STAGE] == ST_KRITI || par[CP_STAGE] == ST_SWARAM); }

/* the player's line to the composer, its rhythm in half aksharas: the theme now (Kriti, Swaram: the piece afresh on
 * it) or of the arc's next kriti (Auto) */
static void send_line(void)
{
    int i, n = nmotif < 16 ? nmotif : 16;
    for (i = 0; i < n; i++) {
        uint32_t dt = motif_at[i + 1] - motif_at[i];
        req.uL[i] = motif[i];
        req.ud[i] = (uint8_t)clampi((int)((dt + 3u) / 6u), 1, 32);
    }
    req.un = n;
    req.uraga = (int)(R() - raga_get(0));
    req.unow = line_stage();
    req.urq++;
    pub.line++;
    CM_BAR();
    rseq++;
    if (!async) {
        take();
        if (req.unow) {                   /* (the host: restarted at once) */
            clock_reset();
            cur_tag = p_rq << 8 | (p_sub & 0xFFu);
            evq_r = evq_w;
        }
    }
}

static void answer_wait(void)
{
    uint32_t at = tick + (uint32_t)(1.5f * VX_SR / spt) + 1u;
    ans_due = (at + 5u) / 6u * 6u;
    if (!ans_due)
        ans_due = 6u;
}
static uint8_t line_due;                  /* a song's: what is due is the line, taken up without an answer */
static void answer_ask(int line)          /* (a song's: the motif or the line is in its log) */
{
    answer_wait();
    line_due = (uint8_t)line;
    if (!line) req.arq++;
}
static void song_answers(int line);
static void answer_after(void)            /* the answer: 1.5 s on, from the next half akshara */
{
    if (playing && nmotif) {
        answer_wait();
        int line = line_stage() && nmotif >= 3;
        song_answers(line);
        if (async && !line) {   /* the producer develops it meanwhile */
            int i;
            for (i = 0; i < 8; i++)
                req.motif[i] = motif[i];
            req.nm = nmotif;
            req.arq++;
            CM_BAR();
            rseq++;
        }
    }
}

static int voice_ok(int v)                /* an instrument there is; the empty place: the singer */
{
    v = clampi(v, PARAMS[CP_VOICE].lo, PARAMS[CP_VOICE].hi);
    return v == VX_VOCAL ? VX_SWARA : v;
}

static void song_turned(int p, int v);
static void do_set(int p, int v)
{
    if ((unsigned)p >= (unsigned)CP_NPARAMS)   /* (unreachable: cm_set checked it; kept against a stray command) */
        return;
    song_turned(p, p == CP_VOICE ? voice_ok(v) : v);
    par[p] = (int16_t)(p == CP_VOICE ? voice_ok(v) : clampi(v, PARAMS[p].lo, PARAMS[p].hi));
    apply(p);
}

static void mg_sound(void)                /* the mangalam's first notes: Madhyamavati, its pace, its drone (Sa, Pa) */
{
    closing = 2;
    apply(CP_KALAM);
    apply(CP_RAGA);
}

static void mg_off(void)                  /* the knobs' raga, pace and drone again */
{
    if (closing) {
        closing = 0;
        apply(CP_KALAM);
        apply(CP_RAGA);
    }
}

static void song_stop(void), band_back(void);
static void music_stop(void)
{
    song_stop();
    playing = 0;
    ans_n = ans_i = 0;
    ans_due = 0;
    nmotif = 0;
    if (ln.src != LS_KEYS)
        lead_stop();
    acc_stop();
    now_set(0, 0, 0, 0, 100);
    mg_off();
    band_back();
}

static struct {
    int pattern, jati, div, next, active;
    float left, phase, inc, env, decay, pulse;
} metronome;

static void practice_mix(float *l,float *r,int n,int mode,const practice_t *p)
{
    const int16_t *v=p->v;
    if (mode&PR_PAUSE) {
        for (int i=0;i<n;i++) l[i]=r[i]=0;
        return;
    }
    vx_practice(l,r,n,mode,p);
    int id=v[PR_TALA], j=v[PR_JATI], div=pr_div(v[PR_NADAI]);
    if (!(mode&PR_TALAM)) {
        metronome.active=0;
        return;
    }
    if (!metronome.active || id!=metronome.pattern || j!=metronome.jati || div!=metronome.div) {
        metronome.active=1;
        metronome.pattern=id;
        metronome.jati=j;
        metronome.div=div;
        metronome.next=0;
        metronome.left=0;
    }
    for (int i=0;i<n;i++) {
        if (metronome.left<=0) {
            int beat=metronome.next/div, sub=metronome.next%div;
            pr_cycle_t c=pr_cycle(id,j,beat);
            pr_meter.beat=beat;
            pr_meter.sub=sub;
            metronome.next=(metronome.next+1)%(c.length*div);
            metronome.left+=60*VX_SR;
            metronome.pulse=sub?.38f:1;
            float accent=v[PR_ACCENT]*.01f;
            float weight=sub?v[PR_SUB]*.006f:beat==0?1+accent:c.start?1+.42f*accent:1-.45f*accent;
            metronome.env=.00155f*v[PR_VOLUME]*weight;
            metronome.phase=0;
            metronome.inc=(410+8*v[PR_TREBLE])*(sub?.65f:!beat?1.6f:c.start?1.22f:1)/VX_SR;
            metronome.decay=sub?.996f:v[PR_CLICK]==1?.9993f:.998f;
        }
        metronome.left-=v[PR_BPM]*div;
        metronome.pulse*=.9997f;
        if (metronome.env>.00001f && v[PR_CLICK]!=2) {
            float x=metronome.phase;
            float y=metronome.env*(fm_sin_turns(x)+.42f*fm_sin_turns(x*(v[PR_CLICK]?2.71f:3.f)));
            l[i]+=y;
            r[i]+=y;
            metronome.env*=metronome.decay;
            metronome.phase+=metronome.inc;
        }
    }
    pr_meter.flash=metronome.pulse;
    pr_meter.phase=clampi((int)(100*(pr_meter.sub+1-metronome.left/(60*VX_SR))/div),0,99);
}


/* The concert clock waits through a lesson. The phrase and the singer's
 * answering space share one sample clock, even if kalam changes. */
static struct phrase_position {
    int8_t notes[RAGA_MAXPH];
    int n, next, set, row, automatic, started, held;   /* held: PHRASES waits for the keys */
    float left;
} lesson;
static volatile unsigned progression;
unsigned cm_advance(void) { return progression; }
void cm_reply(int degree,int variant) { post(C_REPLY,degree,variant); }
void cm_auto(int on) { post(C_AUTO,!!on,0); }
static volatile int lesson_step;
int cm_lesson_step(void) { return lesson_step; }
void cm_lesson(int phrase) { post(C_LESSON,clampi(phrase,0,RAGA_NPRAY),0); }

/* Pack exercise, row, tempo and flow in one audio queue command. */
static int school_ex, school_flow, school_first, school_rows, school_part;   /* part: 0 listen and answer, 1 listen only, 2 answer only */
static unsigned school_holds;
static volatile int school_row, school_phase, book_ex, book_done;
static int book_offset, book_wrap;
int cm_book_ex(void) { return book_ex; }
int cm_book_done(void) { return book_done; }
int cm_school_line(void) { return school_row; }
int cm_school_phase(void) { return school_phase; }

void cm_school(int id,int mode,int ex,int line,int speed,int bpm,int flow)
{
    const raga_t *g=raga_get(id);
    mode=clampi(mode,0,BOOK_DATU);
    ex=clampi(ex,0,school_sets(g,mode)-1);
    line=clampi(line,0,school_count(g,mode,ex)-1);
    int choice=(((mode*32+ex)*64+line)*3+clampi(flow>>1,0,2))*2+(flow&1);
    post(C_SCHOOL,clampi(id,0,RAGA_N-1),
         (choice*3+clampi(speed,0,2))*101+clampi(bpm,40,140)-40);
}

static void school_select(int id)
{
    if (school_id!=id) {
        int dirty=cfg_dirty;
        school_id=id;
        apply(CP_RAGA);
        cfg_dirty=dirty;
    }
}

static int drill_mode=-1, drill_detune;
static drill_t drill;
static void lesson_start(int phrase,int id,int settings)
{
    drill_mode=-1;
    drill_pitch=0;
    lead_stop();
    acc_stop();
    nheld=nmotif=ans_n=ans_i=ans_due=phr_n=phr_i=0;
    if (!lesson.n && !playing) tp_left=tp_next=0;
    school_select(id);
    if (id>=0) {
        int choice=settings/101;
        school_speed=1<<(choice%3);
        school_duration=60.0f*VX_SR/((40+settings%101)*school_speed);
        choice/=3;
        school_flow=choice%2;
        school_part=choice/2%3;
        choice/=3;
        school_row=school_first=choice/2%64;
        school_ex=choice/128%32;
        school_mode=choice/4096;
        school_rows=school_count(R(),school_mode,school_ex);
        school_phase=0;
        if (school_mode>=BOOK) {
            school_first&=~1;
            school_row=school_first;
            book_ex=school_ex;
            book_done=book_offset=book_wrap=0;
            lesson.n=16;
        } else lesson.n=8*school_speed;
    } else lesson.n=phrase?raga_prayoga(R(),phrase-1,lesson.notes,RAGA_MAXPH):0;
    lesson.set=phrase?phrase-1:0;
    lesson.row=lesson.started=lesson.automatic=lesson.held=0;
    lesson_step=lesson.next=0;
    if (id>=0 && school_part==2) lesson.next=lesson.n;
    lesson.left=0;
    if (!lesson.n && !playing) {
        vx_silence();
        apply_tone();
    }
}

void cm_drill(int id,int mode,int set,int row,int bpm,int cents)
{
    if ((unsigned)mode>=COURSE_COUNT || mode==PROGRESS || (unsigned)id>=RAGA_N) return;
    int limit=mode==EAR?raga_get(id)->n+1:mode==IDENTIFY?RAGA_NPRAY:drill_sets(mode);
    set=clampi(set,0,limit-1);
    row=clampi(row,0,drill_rows(mode,set)-1);
    int choice=(mode*64+set)*32+row;
    post(C_DRILL,id,((choice*101+clampi(bpm,40,140)-40)*201+clampi(cents,-100,100)+100));
}
static void drill_start(int id,int arg)
{
    lesson_start(0,id,0);
    drill_detune=arg%201-100;
    arg/=201;
    school_duration=60.0f*VX_SR/(40+arg%101);
    arg/=101;
    drill_mode=arg/2048;
    lesson.set=arg/32%64;
    lesson.row=arg%32;
    if (drill_mode==SWARAJATI || drill_mode==VARNAM) {
        school_row=lesson.row;
        school_speed=drill_detune==1?2:1;
        lesson.n=8;
        return;
    }
    drill=drill_make(R(),drill_mode,lesson.set,lesson.row);
    lesson.n=drill.n;
    if (drill_mode==DAILY) school_duration=VX_SR*.75f;
    if (drill_mode==KORVAI) {
        school_speed=korvai_make(lesson.row,lesson.set).g;
        school_duration/=school_speed;
        return;
    }
    if (drill_mode==RHYTHM) {
        school_speed=1<<lesson.row;
        school_duration/=school_speed;
    }
    if (drill_mode==GAP || drill_mode==GURU) drill_detune=clampi(drill_detune,0,drill.n-1);
}

/* The guru plays two cycles. Keep marking the beat for the third. */
static void rhythm_tick(int n)
{
    if (lesson.left<=0) {
        int div=school_speed, step=lesson.next/div, sub=lesson.next%div;
        int beat=step%drill.n;
        if (step<2*drill.n)
            vx_stroke(sub?VX_MR_KI:pr_cycle(drill.meter,drill.jati,beat).start?VX_MR_DHIN:VX_MR_NAM,
                      sub?.32f:beat?.68f:.95f);
        lesson_step=step;
        lesson.next=(lesson.next+1)%(3*drill.n*div);
        lesson.left+=school_duration;
    }
    lesson.left-=n;
    int sub=(lesson.next+school_speed-1)%school_speed;
    school_phase=clampi((int)(100*(sub+1-lesson.left/school_duration)/school_speed),0,99);
}

/* The guru plays a mukthayam that ends on samam at pulse 2N, then marks the beat while the student
 * answers; the student's must end on samam at 4N. Pulses are matras. */
static void korvai_tick(int n)
{
    korvai_t k=korvai_make(lesson.row,lesson.set);
    if (lesson.left<=0) {
        static const uint8_t sollu[]={VX_MR_THA,VX_MR_KI,VX_MR_TA,VX_MR_KI};
        int p=lesson.next, at=p<2*k.N?korvai_round_at(&k,p):p==2*k.N?4:0;
        if (at==4) vx_stroke(VX_MR_DHIN,.95f);
        else if (at) vx_stroke(at==1?VX_MR_KI:sollu[(p-(2*k.N-k.K)-k.R)%(k.P+k.G)%4],at==2?.95f:.7f);
        else if (!(p%k.g)) vx_stroke(VX_MR_NAM,p%k.N?.28f:.5f);
        lesson_step=p;
        lesson.next=(p+1)%(4*k.N);
        lesson.left+=school_duration;
    }
    lesson.left-=n;
    school_phase=clampi((int)(100*(1-lesson.left/school_duration)),0,99);
}

/* One complete cycle and an equal reply. Keep duration in beats
 * so the final khanda-gati section changes subdivision, not pulse.
 * A row with swaras twice as fast steps in eighths of a beat. */
static void verse_tick(int n)
{
    const piece_t *piece=&pieces[lesson.set];
    if (lesson.left<=0 && !lesson.next && lesson.started && lesson.automatic)
        school_row=(school_row+1)%piece->n;
    const verse_t *v=&piece->rows[school_row];
    int quick=verse_quick(v), div=quick?8:verse_div(piece,v), count=verse_beats(piece)*div;
    float slot=school_duration/(div*school_speed);
    if (lesson.left<=0) {
        int i=lesson.next,k=0,unit=quick?1:2;
        verse_line_t line;
        verse_line(v->score,&line);
        while (k<line.n && line.at[k]<i*unit) ++k;
        if (i==count) lead_stop();
        if (i<count && k<line.n && line.at[k]==i*unit) {
            int end=line.at[k+1]/unit,l=line.l[k];
            if (vx_singer(par[CP_VOICE])) syl=raga_swara_name(R(),l)[0];
            int from=k?line.l[k-1]:RAGA_NONE,to=k+1<line.n?line.l[k+1]:RAGA_NONE;
            lead_note(l,from,to,slot*(end-i),.82f,par[CP_GAMAKA],LS_COMP,1,piece_anya(piece->id,from,l,to)?RAGA_AS:0);
            syl=0;
        }
        lesson.started=1;
        lesson_step=i;
        lesson.next=(i+1)%(count*2);
        lesson.left+=slot;
    }
    lesson.left-=n;
    school_phase=clampi((int)(100*(lesson_step%div+1-lesson.left/slot)/div),0,99);
}

static void lesson_tick(int n)
{
    if (drill_mode==SWARAJATI || drill_mode==VARNAM) { verse_tick(n); return; }
    if (drill_mode==RHYTHM) { rhythm_tick(n); return; }
    if (drill_mode==KORVAI) { korvai_tick(n); return; }
    if (drill_mode==DAILY && school_row>=5*daily_minutes(lesson.set)) return;
    /* Only advance after the entire silent reply, on the audio clock.
     * Keep each activity's flow and cursor in its phrase bookmark. */
    if (lesson.left<=0 && lesson.next==0) {
        if (lesson.started && drill_mode==DAILY) {
            if (++school_row>=5*daily_minutes(lesson.set)) {
                lead_stop();
                return;
            }
            drill=daily_line(R(),school_row,lesson.set);
        }
        if (lesson.started && lesson.automatic) {
            if (drill_mode==ALANKARA || drill_mode==GEETHAM ||
                drill_mode==OCTAVES || drill_mode==KALPANA || drill_mode==ECHO) {
                if (++lesson.row>=drill_rows(drill_mode,lesson.set)) {
                    lesson.row=0;
                    if (drill_mode!=GEETHAM)
                        lesson.set=(lesson.set+1)%drill_sets(drill_mode);
                }
                drill=drill_make(R(),drill_mode,lesson.set,lesson.row);
                lesson.n=drill.n;
            } else if (school_id<0) {
                lesson.set=(lesson.set+1)%RAGA_NPRAY;
                lesson.n=raga_prayoga(R(),lesson.set,lesson.notes,RAGA_MAXPH);
            }
            progression=((progression+65536u)&0xffff0000u) | (lesson.set<<8) | lesson.row;
        }
        lesson.started=1;
    }
    if (drill_mode>=0) {
        if (lesson.left<=0) {
            int i=lesson.next, count=drill.n;
            int curve=drill_mode==CURVE || drill_mode==ORNAMENT, gap=drill_mode==GAP || drill_mode==GURU;
            int second=i>=count, play=!second || (curve && lesson.row!=1) || gap;
            if (i==count) lead_stop();
            if (gap && second && i-count==drill_detune) {
                lead_stop();
                play=0;
            }
            if (drill_mode==DAILY && school_row/daily_minutes(lesson.set)==3) {
                if (!second) vx_stroke(i?VX_MR_NAM:VX_MR_DHIN,.8f);
                play=0;
            }
            lesson_step=i;
            lesson.next=(i+1)%(2*count);
            if (drill_mode==ECHO && second && lesson.held) lesson.next=count+1;
            i%=count;
            if (play && !(drill.holds>>i&1)) {
                int end=i+1;
                while (end<count && (drill.holds>>end&1)) ++end;
                int l=drill.notes[i];
                drill_pitch=drill_mode==MATCH && i?drill_detune:0;
                if (vx_singer(par[CP_VOICE]))
                    syl=drill_mode==EAR || drill_mode==IDENTIFY || gap?'A':raga_swara_name(R(),l)[0];
                lead_note(l,i?drill.notes[i-1]:RAGA_NONE,end<count?drill.notes[end]:RAGA_NONE,
                          school_duration*(end-i),.82f,curve?(second || lesson.row?drill_detune:0):drill_mode<=EAR?0:par[CP_GAMAKA],LS_COMP,1,0);
                syl=0;
            }
            lesson.left+=school_duration;
        }
        lesson.left-=n;
        school_phase=clampi((int)(100*(1-lesson.left/school_duration)),0,99);
        return;
    }
    if (lesson.left<=0) {
        int i=lesson.next, count=lesson.n;
        int study=school_id>=0, book=study && school_mode>=BOOK;
        /* Advance at the end of a complete printed row, before sounding
         * its successor. Keep the last note alive for its full duration. */
        /* A printed row sounds, then the same length of silence for the student's answer; the next row
         * is chosen only when that answer is over. */
        if (book && book_done) return;
        if (book && book_wrap) {
            book_wrap=0;
            if (school_flow) {
                if (school_first+2<school_rows) school_first+=2;
                else if (school_ex+1<school_sets(R(),school_mode)) {
                    ++school_ex;
                    school_first=0;
                    school_rows=school_count(R(),school_mode,school_ex);
                } else {
                    lead_stop();
                    book_done=1;
                    return;
                }
            }
        }
        int j=study ? i%8 : i;
        if (i==count) lead_stop();
        if (study && !j) {
            /* Replay the same group of lines while the student answers. */
            int row=book ? school_first+(i%count)/8 :
                    (school_first+school_flow*((i%count)/8))%school_rows;
            if (book) book_ex=school_ex;
            school_holds=school_line(R(),school_mode,school_ex,row,lesson.notes);
            school_row=row;
        }
        if (i<count && !(study && (school_holds>>j&1)) && !(study && school_part==2)) {
            int L=lesson.notes[j], end=j+1;
            if (study) while (end<8 && (school_holds>>end&1)) ++end;
            float vel=.82f;
            if (study && (school_mode==JANTA || school_mode==DATU || school_mode>BOOK)) {
                if (j && L==lesson.notes[j-1]) vel=.90f;
                else if (end<8 && L==lesson.notes[end]) vel=.68f;
            }
            if (vx_singer(par[CP_VOICE])) syl=raga_swara_name(R(),L)[0];
            lead_note(L,j?lesson.notes[j-1]:RAGA_NONE,end<(study?8:count)?lesson.notes[end]:RAGA_NONE,
                      study?school_duration*(end-j):spt*6,vel,par[CP_GAMAKA],LS_COMP,study || i==0,0);
            syl=0;
        }
        lesson_step=i+(book?book_offset:0);
        int wrapped=0;
        lesson.next=i+1;
        if (study && school_part==1 && lesson.next==count) wrapped=1;
        if (lesson.next==2*count) { wrapped=1; lesson.next=study && school_part==2 ? count : 0; }
        if (wrapped) {
            if (book) book_wrap=1;
            else if (study && school_flow) school_first=(school_first+school_speed)%school_rows;
            if (study && school_part==1) lesson.next=0;
        }
        lesson.left+=school_id>=0 ? school_duration : 6;
    }
    lesson.left-=school_id>=0 ? (float)n : (float)n/spt;
    if (school_id>=0)
        school_phase=clampi((int)(100*((lesson_step%school_speed)+1-lesson.left/school_duration)/school_speed),0,99);
}

/* Owned by the audio thread. The composer event queue, tick and pending
 * accompaniment stay on the concert timeline while a lesson is active. */
static struct bookmark {
    struct phrase_position line;
    struct lead_position note;
    drill_t score;
    int valid, step, syllable, id, speed, mode, ex, flow, first, rows;
    int row, phase, book, done, offset, wrap, course, detune, cents;
    unsigned holds;
    float duration;
} marks[CM_REC+COURSE_COUNT]
#ifndef EN_HOST
    __attribute__((section(".pool")))
#endif
    ;
static struct bow_position concert_bow;
static struct delayed_bow delayed[4];
static int delayed_count, page, concert_paused;
static volatile int held_clock;            /* the lesson paused; another begun, or its page left, goes on */

void cm_visit(int target)
{
    if ((unsigned)target<CM_REC+COURSE_COUNT) post(C_VISIT,target,par_ui[CP_VOICE]);
}
void cm_visit_voice(int target,int voice)
{
    if ((unsigned)target>=CM_REC+COURSE_COUNT) return;
    par_ui[CP_VOICE]=(int16_t)voice_ok(voice);
    edit_part=PART_LEAD;
    cm_visit(target);
}
void cm_pause(int on) { post(C_PAUSE,!!on,0); }
void cm_hold(int on) { post(C_HOLD,!!on,0); }
int cm_held(void) { return held_clock; }

static void keys_off(void), song_voice(int voice);
static void revoice(void)                 /* the notes on their way sound again */
{
    if (ln.src) {
        vx_lead_syll(pub.syl);
        vx_swara_length((int)(ln.len*1000/VX_SR));
        vx_lead_on(lead_hz(),.82f);
        vx_swara_seek((int)ln.pos);
    }
    if (an.on) vx_acc_on(acc_hz(),.65f);
}
static void visit(int target,int voice)
{
    if (target==page) return;
    struct bookmark *b=&marks[page];
    *b=(struct bookmark){
        .line=lesson, .note=ln, .score=drill, .valid=1, .step=lesson_step,
        .syllable=pub.syl, .id=school_id, .speed=school_speed, .mode=school_mode,
        .ex=school_ex, .flow=school_flow, .first=school_first, .rows=school_rows,
        .row=school_row, .phase=school_phase, .book=book_ex, .done=book_done,
        .offset=book_offset, .wrap=book_wrap, .course=drill_mode, .detune=drill_detune,
        .cents=drill_pitch, .holds=school_holds, .duration=school_duration
    };
    if (ln.src==LS_KEYS) b->note.src=LS_NONE;
    if (page==CM_CONCERT) {
        concert_bow=an;
        delayed_count=apn;
        for (int i=0;i<apn;i++) delayed[i]=apend[i];
    }
    lead_stop();
    acc_stop();
    keys_off();
    /* Change timbre between saving the outgoing note and sounding the resumed one. */
    if (voice!=par[CP_VOICE]) song_voice(voice);
    page=target;
    b=&marks[page];
    if (!b->valid) {
        lesson.n=lesson_step=0;
        drill_mode=-1;
        drill_pitch=0;
        school_select(-1);
        return;
    }
    school_select(b->id);
    lesson=b->line;
    lesson_step=b->step;
    school_speed=b->speed;
    school_mode=b->mode;
    school_ex=b->ex;
    school_flow=b->flow;
    school_first=b->first;
    school_rows=b->rows;
    school_row=b->row;
    school_phase=b->phase;
    book_ex=b->book;
    book_done=b->done;
    book_offset=b->offset;
    book_wrap=b->wrap;
    school_holds=b->holds;
    school_duration=b->duration;
    drill=b->score;
    drill_mode=b->course;
    drill_detune=b->detune;
    drill_pitch=b->cents;
    pub.syl=b->syllable;
    ln=b->note;
    revoice();
    if (page==CM_CONCERT) {
        an=concert_bow;
        if (an.on) vx_acc_on(acc_hz(),.65f);
        apn=delayed_count;
        for (int i=0;i<apn;i++) apend[i]=delayed[i];
    }
}
static void forget_pages(void)
{
    for (int i=0;i<CM_REC+COURSE_COUNT;i++) marks[i].valid=0;
    concert_paused=held_clock=page=0;
}

/* Front panel writes bounded halfwords. Take one snapshot per audio callback. */
static const int16_t pr_range[PR_COUNT][3] = {
    {0,21,5},{-50,50,0},{30,180,60},{0,100,72},{0,5,0},{0,2,0},
    {0,100,78},{0,100,88},{0,100,85},{0,100,95},
    {-50,50,0},{-50,50,0},{-50,50,1},{-50,50,0},
    {0,2,0},{0,100,55},{0,100,35},{0,100,18},
    {0,100,52},{0,100,40},{0,100,54},{0,100,22},
    {0,100,55},{0,100,42},{0,100,25},{0,100,35},
    {30,240,80},{0,TALA_N+6,0},{0,6,0},{0,100,65},
    {0,2,0},{0,100,60},{0,100,35},{0,100,45},{0,4,1},{0,1,0}
};
static volatile practice_t practice;
int pr_get(int i) { return (unsigned)i<PR_COUNT ? practice.v[i] : 0; }
int pr_default(int i) { return (unsigned)i<PR_COUNT ? pr_range[i][2] : 0; }
void pr_set(int i, int value)
{
    if ((unsigned)i>=PR_COUNT) return;
    practice.v[i]=value<pr_range[i][0]?pr_range[i][0]:value>pr_range[i][1]?pr_range[i][1]:value;
}
static void close_ask(void)               /* v13: Auto's stop: the concert closes with the mangalam */
{
    if (!playing || closing || !(par[CP_STAGE] == ST_AUTO || par[CP_STAGE] >= ST_CONCERT))
        return;
    closing = 1;
    req.mg++;
    CM_BAR();
    rseq++;
    if (!async) {                         /* (the host: at once, as music_config) */
        take();
        clock_reset();
        cur_tag = p_rq << 8 | (p_sub & 0xFFu);
        evq_r = evq_w;
        mg_sound();
    }
}
static void piece_afresh(int by)
{
    mg_off();                             /* (a new piece in the knobs' raga, the mangalam left) */
    seed = seed * 2654435761u + (uint32_t)(uint16_t)by + 1u;
    tp_rng ^= seed;
    if (playing)
        music_start();
}
static void memory(int m)
{
    mem = m;
    if (!counts()) return;                /* (over a song: after it) */
    ans_due = 0, nmotif = 0;              /* (a line waiting was for the setting before) */
    if (playing && !closing) request(0);  /* (the mangalam goes on to its end; stopped, PLAY asks) */
}
static void song_keep(song_head_t *h)     /* the settings now */
{
    h->magic = SONG_MAGIC;
    h->n = h->m = 0, h->blocks = 0;
    h->seed = seed, h->tp = tp_rng, h->mem = (uint8_t)mem;
    for (int p = 0; p < CP_NPARAMS; p++) h->par[p] = par[p];
    for (int r = 0; r < TN_VOICES; r++) for (int k = 0; k < TN_COUNT; k++) h->tone[r][k] = tone[r][k];
    for (int i = 0; i < 2; i++) h->violin[i] = violin_level[i];
    for (int i = 0; i < PR_COUNT; i++) h->pr[i] = practice.v[i];
}
static void song_set(const song_head_t *h)
{
    for (int p = 0; p < CP_NPARAMS; p++) do_set(p, h->par[p]);
    mem = clampi(h->mem, 0, MEM_N - 1);
    seed = h->seed, tp_rng = h->tp;
    tone_dirty = 1;
}
#include "song.h"
static void keys_off(void) { while (nheld) song_note(S_OFF, held[nheld - 1], 1), nheld--; }      /* (let go in the song too) */
static void song_voice(int voice)          /* a lesson's instrument, or the concert's again: not the player's turn */
{
    int own = sg.own;
    sg.own = 1, do_set(CP_VOICE, voice), sg.own = (uint8_t)own;
}
#include "band.h"
void cm_band(int m) { m = clampi(m, 0, BAND_N - 1), band_ui = (uint8_t)m; post(C_BAND, m, 0); }
static void song_answers(int line) { if (async && sg.mode == CM_SONG_ROLL && log_op(S_ANSWER)) log_byte(line); }
static int song_plays(void) { return sg.mode == CM_SONG_PLAY; }
static int song_due(void) { return sg.resets; }
static int song_shut(void) { return sg.wait; }
static int song_waits(uint32_t tag) { return tag == cur_tag || !sg.resets || (tag & 0xFFu) != sg.want; }
static void song_reset(int sub)           /* the sound has gone over to a piece begun afresh */
{
    sg.resets = 0;
    if (async && sg.mode == CM_SONG_ROLL && log_op(S_RESET)) log_byte(sub);
}
static void song_turned(int p, int v)     /* over a song, the player turns the music itself: it goes on from there, live */
{
    if (sg.mode == CM_SONG_PLAY && !sg.own && v != par[p] &&
        (p == CP_RAGA || p == CP_TALA || p == CP_STAGE || (p == CP_VOICE && vx_singer(v) != vx_singer(par[p]))))
        sg.loose = 1;
}
static void start(void)                   /* PLAY */
{
    tp_next = 0;
    tp_left = 0.0f;
    playing = 1;
    nmotif = 0;
    handed = 0;
    pub.ev_sum = 0;
    band.items = 0;
    music_start();
    toff = (uint32_t)(3.0f * VX_SR / spt);
    if (par[CP_VOICE] == VX_NADASWARAM && toff <= OPEN_TICKS)
        toff = OPEN_TICKS + 1;            /* (slow kalams: the tavil's whole opening, from tick 1, the first the clock plays) */
    ml_rng = seed | 1u;
}

static void drain(void)
{
    while (cq_r != cq_w) {
        cmd_t c = cq[cq_r % NCMD];
        switch (c.op) {
        case C_BAND: band_set(c.a); break;
        case C_VISIT: held_clock=0; visit(c.a,c.b); break;
        case C_PAUSE: concert_paused=c.a; break;
        case C_HOLD: held_clock=c.a; break;
        case C_REPLY:
            if (drill_mode==ECHO && lesson_step>=drill.n) {
                lesson.held=1;
                if (c.a==RAGA_NONE) break;
                int l=raga_clampl(R(),c.a);
                syl=raga_swara_name(R(),l)[0];
                lead_note(l,RAGA_NONE,RAGA_NONE,.35f*VX_SR,.76f,par[CP_GAMAKA],LS_COMP,1,c.b?RAGA_AS:0);
                syl=0;
            }
            break;
        case C_AUTO: lesson.automatic=c.a; break;
        case C_SET:
            do_set(c.a, c.b);
            if (c.a == CP_VOICE && band.home >= 0) band.home = par[CP_VOICE], band_home_ui = (int8_t)band.home;   /* (chosen by hand: theirs) */
            if (c.a == CP_VOICE && page == CM_CONCERT) sg.par[CP_VOICE] = -1;   /* (the same one again stops its note too: a move) */
            break;
        case C_DRILL: held_clock=0; drill_start(c.a,c.b); break;
        case C_SCHOOL: held_clock=0; lesson_start(0,c.a,c.b); break;
        case C_LESSON: held_clock=0; lesson_start(c.a,-1,0); break;
        case C_PLAY:
            concert_paused=0;
            if (c.a && !playing)
                start();
            else if (!c.a && playing)
                music_stop();
            break;
        case C_CLOSE: song_note(S_CLOSE, 0, 0), close_ask(); break;
        case C_KEY: c.a = (int16_t)raga_snap(R(), c.a);   /* fall through */
        case C_SWARA: song_note(c.b ? S_ON : S_OFF, c.a, 1), key(c.a, c.b); break;
        case C_PHRASE: song_note(S_PHRASE, c.a, 1), phrase_start(c.a); break;
        case C_MEMORY: song_note(S_MEM, c.a, 1), memory(c.a); break;
        case C_SEED:
            if (song_plays()) sg.loose = 1;
            song_note(S_SEED, c.b, 2), piece_afresh(c.b);
            break;
        case C_MARK:
            song_mark();
            break;
        case C_REC:
            if (sg.mode == CM_SONG_OFF) sg.ask = 1;
            break;
        case C_SONG:
            if (playing) break;
            concert_paused = 0;
            song_from();
            band.items = 0;
            break;
        case C_PANIC:
            forget_pages();
            drill_pitch=0; drill_mode=-1;
            school_select(-1);
            lesson.n=0;
            song_stop();
            mg_off();
            playing = 0;
            nheld = nmotif = phr_n = phr_i = 0;
            ans_n = ans_i = 0;
            ans_due = 0;
            ln.src = LS_NONE;
            metronome.active=0;
            vx_silence();
            apply_tone();
            break;
        default: break;
        }
        cq_r++;
    }
    song_diff();
    if (tone_dirty)
        apply_tone();
    if (cfg_dirty)
        music_config();
    song_here();
}

void pr_switch(int mode)
{
    practice_mode=mode;
}

void cm_init(void)
{
    yours_kept = 0;
    forget_pages();
    metronome.active=0;
    practice_mode=0;
    school_id=-1;
    drill_pitch=0; drill_mode=-1;
    lesson.n=lesson_step=0;
    for (int i=0;i<PR_COUNT;i++) pr_set(i,pr_range[i][2]);
    int p;
    comp_init(&comp, 1);                      /* (its dice never at 0: a setting restored at power-on asks it for a piece before the first PLAY) */
    cq_w = cq_r = 0;
    sg.mode = CM_SONG_OFF, sg.resets = 0;
    evq_r = evq_w;
    for (p = 0; p < CP_NPARAMS; p++)
        par_ui[p] = par[p] = PARAMS[p].def;
    mem = mem_ui = MEM_KEEP;
    kept.n = kept.fresh = 0, gone = req.urq;
    playing = 0;
    nheld = nmotif = 0;
    ans_n = ans_i = 0;
    ans_due = 0;
    ln.src = LS_NONE;
    strikes = acc_strikes = 0;                /* (the same calls render the same audio: no state from before) */
    phr_dyn = 1.0f;
    seed = 1u;
    tp_rng = 12345u;
    ml_rng = 1u;
    ml_ph = 0;
    tp_next = 0;
    tp_left = 0.0f;
    cm_tone_load(0, 0);
    vx_init();
    for (p = 0; p < CP_NPARAMS; p++)
        apply(p);
    cfg_dirty = 0;
    closing = 0;
    now_.item = 0;
    pub = (cm_status_t){0};   /* (ev_late too) */
    pub.swara = -1;
    pub.acc_swara = -1;
}

void cm_set(int p, int v)
{
    if (p < 0 || p >= CP_NPARAMS)
        return;
    v = p == CP_VOICE ? voice_ok(v) : clampi(v, PARAMS[p].lo, PARAMS[p].hi);
    if (p == CP_VOICE)
        edit_part = 0;
    par_ui[p] = (int16_t)v;
    post(C_SET, p, v);
}

#ifdef EN_HOST
int cm_line_on(void) { return comp.user_on; }
#endif
int cm_line_get(int raga, int8_t L[CM_LINE], uint8_t d[CM_LINE])
{
    int mine = req.un >= 3 && req.urq != gone && req.uraga == raga, i, n = mine ? req.un : kept.raga == raga ? kept.n : 0;
    for (i = 0; i < n; i++)
        L[i] = mine ? req.uL[i] : kept.L[i], d[i] = mine ? req.ud[i] : kept.d[i];
    return n;
}
void cm_line_set(int raga, const int8_t *L, const uint8_t *d, int n)
{
    for (int i = 0; i < n; i++)
        kept.L[i] = L[i], kept.d[i] = d[i];
    kept.n = n, kept.raga = raga;
    line_ver++;
    gone = req.urq;                           /* (the notes played before are let go, with none in their place too) */
    if (n || raga < 0) kept.fresh = 1;
}

void cm_memory(int m) { mem_ui = clampi(m, 0, MEM_N - 1); post(C_MEMORY, mem_ui, 0); }
int cm_memory_get(void) { return mem_ui; }

int cm_now(int p)
{
    if (!pub.item && pub.closing != 2)    /* (the mangalam's own) */
        return cm_get(p);
    return p == CP_RAGA ? pub.raga : p == CP_TALA ? pub.tala : p == CP_KALAM ? pub.kalam : cm_get(p);
}

int cm_get(int p) { return p >= 0 && p < CP_NPARAMS ? par_ui[p] : 0; }
void cm_play(int on) { post(C_PLAY, on != 0, 0); }
void cm_key(int semi, int on) { post(C_KEY, clampi(semi, -60, 60), on != 0); }
void cm_swara(int L, int on) { post(C_SWARA, clampi(L, -40, 40), on != 0); }
void cm_phrase(int i) { post(C_PHRASE, clampi(i, 0, RAGA_NPRAY + 1), 0); }
void cm_seed(uint32_t s) { post(C_SEED, 0, (int)(s & 0x7FFFu)); }
void cm_panic(void) { post(C_PANIC, 0, 0); }
void cm_close(void) { post(C_CLOSE, 0, 0); }

static int comp_quiet(void)              /* the composer's lead yields to the keys, a pending answer, the answer */
{
    return nheld || phr_n || ans_due || ans_i < ans_n || ln.src == LS_ANSWER;
}

/* the talam (the periya melam's, with the nadaswaram): keeps the tala, a stroke on each akshara, open on samam and at
 * each anga's start, held closed between; silent where there is no tala (alapana, tanam) */
static void talam(void)
{
    const tala_t *t = tala_get(T());
    uint32_t a, g;
    int i, open = 0;
    if (par[CP_VOICE] != VX_NADASWARAM || !(pub.stage == ST_KRITI || pub.stage == ST_SWARAM || pub.stage == ST_PALLAVI)
        || tick < cur_g0 + toff || (tick - toff - cur_g0) % TALA_TPA)
        return;
    a = (tick - toff - cur_g0) / TALA_TPA % t->aksharas;
    for (i = 0, g = 0; i < t->nangas; g += t->anga[i++])
        open |= a == g;
    vx_stroke(open ? VX_TL_OPEN : VX_TL_CLOSED, a == 0 ? 0.8f : open ? 0.6f : 0.4f);
    pub.talam++;
}

/* the tavil outside the tala, with the nadaswaram (B. M. Sundaram, PAC Tala Vadya Seminar 3; docs/NADASWARAM_
 * RESEARCH.md): it plays before the nadaswaram, its first "tom" before the tala's start (vishama graha), the phrase
 * ending in a change of gait (gatibheda: here tisra) on the nadaswaram's entry; in the alapana and the tanam it never
 * rests, playing soft solfa phrases at the kalapramana (anusarippigai) that never mar the nadaswaram; where the
 * nadaswaram stops on a note for long, rolling syllables (uruttu chorkal), swelling, give the player rest. */
#define OPEN_N 10
static const uint8_t OPEN_T[OPEN_N] = {0, 6, 9, 12, 15, 18, 22, 26, OPEN_TICKS, OPEN_TICKS};   /* ticks: 2 1/2 aksharas, the last 3 in
                                                                              * 4-tick (tisra) steps */
static const uint8_t OPEN_S[OPEN_N] = {VX_TV_TOM, VX_TV_TOM, VX_TV_TA, VX_TV_TOM, VX_TV_KI, VX_TV_TA, VX_TV_KI,
                                       VX_TV_TA, VX_TV_TOM, VX_TV_DIN};
static const uint8_t OPEN_V[OPEN_N] = {100, 90, 70, 95, 60, 80, 65, 85, 110, 90};
/* anusarippigai: four 4-aksharas phrases, a matra (3 ticks) a letter: o tom, h dhi, d din, t ta, k ki, . rest */
static const char *const ANU[4] = {"o..tk.t.o...t.k.", "o.t.k.t.o.k...t.", "o...tk..o.t.kt..", "o.k.t...o..tk.t."};
static int ml_stroke(char ch)
{
    return ch == 'o' ? VX_TV_TOM : ch == 'h' ? VX_TV_DHI : ch == 'd' ? VX_TV_DIN : ch == 't' ? VX_TV_TA
         : ch == 'k' ? VX_TV_KI : -1;
}
static void tavil_hit(int k, float vel)
{
    vx_stroke(k, vel);
    pub.hands[k == VX_TV_TOM || k == VX_TV_DHI]++;
    pub.tavil++;
}
static void melam(void)
{
    int i;
    pub.melam = 0;
    if (par[CP_VOICE] != VX_NADASWARAM)
        return;
    if (tick <= toff) {                   /* the opening */
        int at = (int)tick - ((int)toff - OPEN_T[OPEN_N - 1]);
        pub.melam = 1;
        for (i = 0; i < OPEN_N; i++)
            if (at == OPEN_T[i])
                tavil_hit(OPEN_S[i], (float)OPEN_V[i] * (1.0f / 127.0f));
        return;
    }
    if (!(pub.stage == ST_ALAPANA || pub.stage == ST_TANAM))
        return;
    if (ln.src == LS_COMP && ln.len >= 1.2f * VX_SR && ln.pos >= 0.25f * VX_SR && ln.len - ln.pos > 0.2f * VX_SR) {
        float t = ln.pos / ln.len;        /* uruttu: rolling, 6 a akshara, swelling over the held note */
        pub.melam = 3;
        if (!((tick - toff) % 2)) {
            static const uint8_t ROLL[4] = {VX_TV_DIN, VX_TV_KI, VX_TV_TA, VX_TV_KI};
            int k = (int)((tick - toff) / 2 % 4);
            tavil_hit(!((tick - toff) % TALA_TPA) ? VX_TV_TOM : ROLL[k], 0.3f + 0.4f * t);
        }
        return;
    }
    pub.melam = 2;                        /* anusarippigai, soft */
    if ((tick - toff) % 3)
        return;
    {
        int m = (int)((tick - toff) / 3 % 16), k;
        if (!m) {
            ml_rng = ml_rng * 1664525u + 1013904223u;
            ml_ph = (int)(ml_rng >> 30);
        }
        k = ml_stroke(ANU[ml_ph][m]);
        if (k >= 0)
            tavil_hit(k, k == VX_TV_TOM ? 0.3f : 0.2f);
    }
}

static void music(int n)                  /* the clock, the events due, the lead's pitch */
{
    tfrac += (float)n;
    while (tfrac >= spt) {
        tfrac -= spt;
        tick++;
        talam();
        melam();
    }
    for (;;) {                            /* (the composer's time always moves on: never stuck) */
        const comp_ev_t *pe = peek();
        if (!pe || pe->at + toff > tick || (pe->at + toff == tick && (pe->half & 1) && tfrac < 0.5f * spt))
            break;
        if (pe->kind == EV_END) {         /* the mangalam sung: the concert is over */
            evq_r++;
            music_stop();
            pub.ends++;
            break;
        }
        if (pe->kind == EV_ITEM) {
            now_set(pe->section + 1, pe->part, pe->vel, pe->depth, pe->stroke);
            if (pe->part == CF_MAIN || pe->part == CF_SLOW)
                pub.stage = ST_ALAPANA;   /* (the breath before it: not the last piece's kriti, nor beats) */
            nmotif = 0;                   /* (a motif begun in the last raga) */
            band_item(pe->part);
            ans_n = ans_i = 0, ans_due = 0;
            pub.back = (uint8_t)(pub.back + pe->accent);
            evq_r++;
            continue;
        }
        if (pe->kind == EV_RAGA) {        /* the ragamalika: the notes from here in this raga; one still ringing keeps its own,
                                           * and the drone and the strings stay as they are tuned */
            ln.was = an.was = (uint8_t)(now_.raga + 1);
            now_.raga = pe->vel;
            band_raga();
            nmotif = 0;
            ans_n = ans_i = 0, ans_due = 0;
            evq_r++;
            continue;
        }
        if (pe->kind == EV_TALA) {        /* the main piece's, turned while it was still in free time */
            now_.tala = pe->depth;
            evq_r++;
            continue;
        }
        if (pe->at + toff + 1u < tick)
            pub.ev_late++;
        pub.ev_sum = (pub.ev_sum ^ (pe->at << 8 ^ (uint32_t)(uint8_t)pe->L << 4 ^ pe->stroke ^ (uint32_t)pe->kind << 24)) *
                     16777619u;
        if (pe->kind == EV_STROKE) {
            int k = pe->stroke;
            vx_stroke(k, (float)pe->vel * (1.0f / 127.0f));
            if (k >= VX_GH_NAM)
                pub.hands[k >= VX_KJ_BASS ? 3 : 2]++;
            else {
                if (k < VX_MR_THA || k >= VX_MR_THAM)
                    pub.hands[0]++;
                if (k >= VX_MR_THA)
                    pub.hands[1]++;
            }
        } else if (pe->acc && !(handed = !(req.acc & 3) && pe->stage == ST_ALAPANA && (handed || ln.src == LS_NONE))) {
            if ((par[CP_VOICE] == VX_NADASWARAM || vx_has_violin(par[CP_VOICE])) && !comp_quiet() &&
                apn < 4)
                apend[apn].e = *pe, apend[apn++].wait = ACC_LAG;
        } else if (!comp_quiet()) {
            if (!pe->acc) band_note(pe);
            if (!pe->acc) handed = 0;     /* (the violin left in its own alapana: the lead sings on from there) */
            /* Swaram includes a theme and returns. For a solfa voice,
             * pronounce those as well. Free alapana carries one vowel. */
            int solfa=pe->part==PT_SWARA || pe->part==PT_KORVAI;
            if (vx_singer(par[CP_VOICE]) && pe->stage==ST_SWARAM) solfa=1;
            syl=vx_singer(par[CP_VOICE]) && solfa ? raga_swara_name(R(),pe->L)[0] : 0;
            if (pe->part==PT_TANAM && pe->stroke) alapana=pe->stroke, tanam=1+(pe->accent!=0);
            else alapana=pe->stage==ST_ALAPANA && vx_singer(par[CP_VOICE]) ? alapana_syll(pe) : 0;
            float breath=0;
            if (vx_singer(par[CP_VOICE]) && !solfa && (pe->stage==ST_KRITI || pe->stage==ST_PALLAVI)) {
                alapana=pe->prev==RAGA_NONE || pe->accent ? '*' : '-';
                breath=song_breath(pe);
            }
            lead_note(pe->L, pe->prev, pe->next, ev_len(pe)-breath, (float)pe->vel * (1.0f / 127.0f),
                      pe->depth, LS_COMP, alapana ? alapana != '-' : pe->prev == RAGA_NONE || pe->accent, pe->anya);
            if (breath>0) ln.sung=1;       /* (let go there, not held to the next note) */
            syl = alapana = tanam = 0;
        }
        pub.stage = pe->stage;
        if (pe->kind == EV_NOTE && !pe->acc) pub.second = pe->half >> 2 & 1;
        if (pe->kind == EV_NOTE && !pe->acc)   /* the pallavi's phase, from the lead's notes (the strokes keep it) */
            pphase = pe->part == PT_NIRAVAL ? 8 : pe->stage != ST_PALLAVI ? 0 : pe->part == PT_TRIKALAM ? 9
                   : pe->part == PT_SWARA ? 10 : 0;
        pub.solo = pe->part == PT_TANI ? 1 : pe->part == PT_MOHARA ? 2 : pe->part == PT_KORVAI ? 3
                 : pe->part == PT_GHATAM ? 4 : pe->part == PT_KANJIRA ? 5 : pe->part == PT_KORAIPPU ? 6
                 : pe->part == PT_TISRA ? 7 : pe->stage == ST_PALLAVI || pphase == 8 ? pphase : 0;
        evq_r++;
    }
    clock_v = (int32_t)(tick - toff);
    if (ans_due && tick >= ans_due && line_stage() && nmotif >= 3) {   /* a line in Kriti, Swaram: the piece on it */
        send_line();
        ans_due = 0;
        nmotif = 0;
    }
    if (ans_due && tick >= ans_due && line_due && song_exact())
        ans_due = 0;
    if (ans_due && tick >= ans_due && (!async || ans_ok == req.arq)) {   /* the answer begins (when developed) */
        if (nmotif >= 3 && mem != MEM_OFF && (par[CP_STAGE] == ST_AUTO || par[CP_STAGE] >= ST_CONCERT))
            send_line();                  /* (Auto: kept for the arc's next kriti) */
        if (async) {
            int i;
            ans_n = ans_nn;
            for (i = 0; i < NANS; i++)    /* (all of it: the bounds checker sees past the end) */
                ans[i] = ans_nx[i];
        } else
            ans_n = comp_develop(&comp, motif, nmotif, ans, 48);
        ans_i = 0;
        ans_t0 = tick;
        ans_due = 0;
        nmotif = 0;
    }
    while (ans_i < ans_n && ans_t0 + ans[ans_i].at <= tick) {
        comp_ev_t *e = &ans[ans_i++];
        lead_note(e->L, e->prev, e->next, (float)e->dur * spt, (float)e->vel * (1.0f / 127.0f), e->depth,
                  LS_ANSWER, e->prev == RAGA_NONE || e->accent, 0);
    }
}

static void schedule(int n)
{
    int k;
    if (lesson.n) lesson_tick(n);
    else if (playing && !song_shut()) {
        band.blocks++;
        music(n);
        if (playing) song_time();
    }
    phrase_tick(n);
    if (comp_quiet() || (par[CP_VOICE] != VX_NADASWARAM && !vx_has_violin(par[CP_VOICE])))
        acc_stop();                       /* (the violin yields as the lead does) */
    for (k = 0; k < apn; k++)
        if ((apend[k].wait -= (float)n) <= 0.0f) {
            int j;
            acc_note(&apend[k].e);
            for (j = k + 1; j < apn; j++)
                apend[j - 1] = apend[j];
            apn--, k--;
        }
    if (an.on) {
        an.pos += (float)n;
        if (an.pos > an.len + 2.0f * VX_BLOCK)
            acc_stop();                   /* (a rest: nothing followed) */
        else
            vx_acc_pitch(acc_hz());
    }
    if (ln.src != LS_NONE) {
        ln.pos += (float)n;
        if (ln.src != LS_KEYS && ln.pos > ln.len + (ln.sung == 2 ? 0.4f * VX_SR : 2.0f * VX_BLOCK)) {   /* (a singer does not
                                           * tongue a gap inside a phrase: the note is held to the next) */
            lead_stop();                  /* (a rest: nothing followed) */
            if (ln.sung)
                vx_alapana_breath();
        }
        else {
            vx_lead_pitch(lead_hz());
            if (par[CP_VOICE] == VX_NADASWARAM || par[CP_VOICE] == VX_FLUTE || vx_singer(par[CP_VOICE]) || par[CP_VOICE] == VX_SAX)
                vx_lead_breath(lead_breath());
        }
    }
    vx_ottu(playing || lesson.n);                     /* (temple only: the ottu sounds while the music plays) */
    if (!playing && !lesson.n)
        return;
    tp_left -= (float)n;
    while (tp_left <= 0.0f) {
        if (tp_next==0 && practice.v[PR_LINK] && practice.v[PR_FIRST]==5) tp_next=1;
        vx_tanpura_pluck(tp_next, 0.85f + 0.1f * (tp_jitter() - 1.0f) * 25.0f);
        if (practice.v[PR_LINK]) {
            practice_t p=practice;
            tp_left+=pr_gap(p.v,tp_next)*VX_SR*60/p.v[PR_SPEED]*
                     (1+(tp_jitter()-1)*.025f*p.v[PR_VARY]);
        } else tp_left += TP_GAP[tp_next] * VX_SR * tp_jitter();
        tp_next = (tp_next + 1) % VX_NSTRING;
    }
}

static float soft(float x)                /* a rational soft clip: transparent below ~-6 dBFS, never past 1 */
{
    x = fm_clampf(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

void cm_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f);
    int32_t *usb = cm_usb_out;
    float l[VX_BLOCK], r[VX_BLOCK];
    int s;
    drain();
    int mode=practice_mode;
    practice_t snapshot;
    int link=practice.v[PR_LINK];
    if (mode || link) snapshot=practice;
    vx_link(link && !mode?&snapshot:0);
    static float open_ = 1.0f;            /* 1 sounding, 0 paused: 5 ms between, no click */
    while (n) {
        int k = n > VX_BLOCK ? VX_BLOCK : (int)n, i, still = held_clock || (page == CM_CONCERT && concert_paused);
        if ((still && open_ <= 0.0f) || (page==CM_MENU && !mode)) {
            for (i=0;i<k;i++) l[i]=r[i]=0;
        } else if (mode) practice_mix(l,r,k,mode,&snapshot);
        else {
            if (playing && !lesson.n) song_moves();
            schedule(k);
            vx_render(l, r, k);
            if (still || open_ < 1.0f)
                for (i = 0; i < k; i++) {
                    open_ = fm_clampf(open_ + (still ? -1.0f : 1.0f) / 220.0f, 0.0f, 1.0f);
                    l[i] *= open_, r[i] *= open_;
                }
        }
        for (i = 0; i < k; i++) {
            if (usb) {
                usb[2 * i] = (int32_t)(soft(l[i]) * 8300000.0f);
                usb[2 * i + 1] = (int32_t)(soft(r[i]) * 8300000.0f);
            }
            out[2 * i] = (int32_t)(soft(l[i] * gain) * 8300000.0f);
            out[2 * i + 1] = (int32_t)(soft(r[i] * gain) * 8300000.0f);
        }
        if (usb)
            usb += 2 * k;
        out += 2 * k;
        n -= (uint32_t)k;
    }
    pub.playing = playing && !concert_paused;
    pub.closing = closing;
    pub.item = now_.item, pub.form = now_.form, pub.pct = now_.pct;
    pub.raga = (uint8_t)(R() - raga_get(0)), pub.tala = (uint8_t)T(), pub.kalam = (uint8_t)kalam_now();
    if (!playing) {
        pub.stage = (uint8_t)par[CP_STAGE];
        pub.solo = 0;
        pub.melam = 0;
    } else if (closing)
        pub.solo = 11;                    /* (the screen: MANGALAM) */
    pub.keys_held = (uint8_t)nheld;
    pub.ev_ahead = (uint8_t)(evq_w - evq_r);
    pub.answering = ln.src == LS_ANSWER;
    pub.swara = ln.src != LS_NONE ? (int8_t)raga_note(R(), ln.L) : -1;
    pub.acc_swara = an.on ? (int8_t)raga_note(R(), an.L) : -1;
    pub.acc_strikes = acc_strikes;
    pub.octave = ln.src != LS_NONE ? (int8_t)raga_octave(R(), ln.L) : 0;
    pub.anya = (uint8_t)(ln.src != LS_NONE && ln.anya);
    pub.lead_src = ln.src;
    pub.strikes = strikes;
    if (playing && (pub.stage == ST_KRITI || pub.stage == ST_SWARAM || pub.stage == ST_PALLAVI) && tick >= cur_g0 + toff) {
        pub.aksharas = (uint8_t)tala_get(T())->aksharas;
        pub.tala_phase=(uint8_t)(100.0f*((tick-toff-cur_g0)%TALA_TPA+tfrac/spt)/TALA_TPA);
        pub.akshara = (uint8_t)((tick - toff - cur_g0) / TALA_TPA % pub.aksharas);
    } else
        pub.tala_phase = pub.akshara = pub.aksharas = 0;
    for (s = 0; s < VX_NSTRING; s++)
        pub.tanpura[s] = vx_string_level(s);
}

void cm_status(cm_status_t *s) { *s = pub; }
int cm_ok(void) { return vx_ok(); }
