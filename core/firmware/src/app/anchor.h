/* SPDX-License-Identifier: GPL-3.0-only */
/* Each raga's own setup, its anchor. SAVE keeps the raga chosen: its knobs, its mix, its FX sound, the keys' octave, the
 * Memory and the player's notes. Turning to that raga brings them back. A raga without an anchor plays with the usual
 * settings, which an anchored raga never changes. The stage is the concert's, not a raga's.
 * Flash: ragas 0-51 in OBJ_PACK, 52-103 in OBJ_PROJ_B (unused here before), 104-150 after the tones in OBJ_SCENE1,
 * 151 and 152 at the ends of the first two, 153 (and two more, when they come) at the end of the last: a save from before
 * still loads. */
typedef struct {
    uint8_t kalam;                         /* 0: no anchor */
    uint8_t gamaka, mix[4];
    uint8_t voice_tala, sruti_oct_mem;     /* voice | tala << 5; sruti | (octave + 1) << 4 | memory << 6 */
    uint8_t n;                             /* the player's notes */
    uint8_t fx[CM_FX];
    int8_t L[CM_LINE];
    uint8_t d[CM_LINE];
} anchor_t;
#define ANCHOR_MAGIC 0x31434E41u           /* "ANC1" */
#define A_BOX 52
#define A_LAST 47
#define A_MORE (2 * A_BOX + A_LAST)      /* from this raga on: one in each a_box, */
#define A_REST 3                         /* then these after a_last's */
static struct { uint32_t magic; anchor_t r[A_BOX], more; } a_box[2] EN_POOL;
static struct { cm_tones_t tones; uint32_t magic; anchor_t usual, r[A_LAST], rest[A_REST]; } a_last EN_POOL;   /* the usual tones, settings */
typedef char anchor_fit[sizeof(anchor_t) == 72 && RAGA_N <= A_MORE + 2 + A_REST && sizeof a_box[0] <= PLAT_STORE_MAX &&
                        sizeof a_last <= PLAT_STORE_MAX && TALA_N <= 8 && VX_NLEAD <= 32 && MEM_N <= 4 ? 1 : -1];
static int a_own;                          /* 1: the settings now are this raga's alone; the usual ones wait in a_last */
static int voice_page, concert_voice;
static int melodic_lesson(int p);
static int concert_lead(void);

static anchor_t *anchor(int id) { return id >= A_MORE + 2 ? &a_last.rest[id - A_MORE - 2] : id >= A_MORE ? &a_box[id - A_MORE].more : id < 2 * A_BOX ? &a_box[id / A_BOX].r[id % A_BOX] : &a_last.r[id - 2 * A_BOX]; }
static int anchored(int id) { return anchor(id)->kalam != 0; }

static void anchor_check(anchor_t *r, int id)    /* anything out of range: no anchor */
{
    const raga_t *g = raga_get(id);
    int voice = r->voice_tala & 31, ok = r->kalam >= cm_param(CP_KALAM)->lo && r->kalam <= cm_param(CP_KALAM)->hi && r->gamaka <= 100 &&
        voice <= cm_param(CP_VOICE)->hi && r->voice_tala >> 5 < TALA_N && (r->sruti_oct_mem & 15) <= cm_param(CP_SRUTI)->hi &&
        (r->sruti_oct_mem >> 4 & 3) < 3 && (r->sruti_oct_mem >> 6) < MEM_N && (!r->n || (r->n >= 3 && r->n <= CM_LINE)) && cm_fx_ok(voice, r->fx);
    for (int i = 0; ok && i < 4; i++) ok = r->mix[i] <= 100;
    for (int i = 0; ok && i < r->n; i++) ok = r->L[i] >= RAGA_LMIN(g) && r->L[i] <= RAGA_LMAX(g) && r->d[i] >= 1 && r->d[i] <= 32;
    if (!ok) memset(r, 0, sizeof *r);
}

static void anchor_take(anchor_t *r, int id)     /* the settings now (id < 0: the usual ones, no raga's notes) */
{
    memset(r, 0, sizeof *r);
    r->kalam = (uint8_t)cm_get(CP_KALAM);
    r->gamaka = (uint8_t)cm_get(CP_GAMAKA);
    for (int i = 0; i < 4; i++) r->mix[i] = (uint8_t)cm_get(CP_TANPURA + i);
    r->voice_tala = (uint8_t)(concert_lead() | cm_get(CP_TALA) << 5);
    r->sruti_oct_mem = (uint8_t)(cm_get(CP_SRUTI) | (ui.octave + 1) << 4 | cm_memory_get() << 6);
    cm_fx_get(concert_lead(), r->fx);
    if (id >= 0) r->n = (uint8_t)cm_line_get(id, r->L, r->d);
}

static int anchor_changed(int id)          /* what SAVE would keep is not what this raga has kept */
{
    anchor_t r;
    anchor_take(&r, id);
    return memcmp(&r, anchor(id), sizeof r) != 0;
}

static void anchor_factory(anchor_t *r)
{
    memset(r, 0, sizeof *r);
    r->kalam = (uint8_t)cm_param(CP_KALAM)->def;
    r->gamaka = (uint8_t)cm_param(CP_GAMAKA)->def;
    for (int i = 0; i < 4; i++) r->mix[i] = (uint8_t)cm_param(CP_TANPURA + i)->def;
    r->voice_tala = (uint8_t)(cm_param(CP_VOICE)->def | cm_param(CP_TALA)->def << 5);
    r->sruti_oct_mem = (uint8_t)(cm_param(CP_SRUTI)->def | 1 << 4 | MEM_KEEP << 6);
}

static void anchor_give(const anchor_t *r)       /* the knobs, the mix, the octave, the Memory */
{
    int voice = r->voice_tala & 31;
    cm_set(CP_TALA, r->voice_tala >> 5);
    cm_set(CP_KALAM, r->kalam);
    cm_set(CP_GAMAKA, r->gamaka);
    cm_set(CP_SRUTI, r->sruti_oct_mem & 15);
    for (int i = 0; i < 4; i++) cm_set(CP_TANPURA + i, r->mix[i]);
    if (melodic_lesson(voice_page)) concert_voice = voice;   /* (a lesson keeps its own voice) */
    else if (voice != cm_get(CP_VOICE)) cm_set(CP_VOICE, voice);
    ui.octave = (int8_t)((r->sruti_oct_mem >> 4 & 3) - 1);
    if (cm_memory_get() != r->sruti_oct_mem >> 6) cm_memory(r->sruti_oct_mem >> 6);
}

static void raga_go(int id)                /* every turn to another raga */
{
    const anchor_t *r = anchor(id);
    if (id == cm_get(CP_RAGA)) return;
    if (tape.on) { cm_set(CP_RAGA, id); return; }        /* (over a song: the raga alone; the setups wait) */
    if (!a_own) {                          /* (turned on a raga without an anchor: the usual settings from now on) */
        anchor_take(&a_last.usual, -1);
        cm_tone_save(&a_last.tones);
    }
    cm_set(CP_RAGA, id);
    if (a_own) cm_tone_load(&a_last.tones, sizeof a_last.tones);
    if (r->kalam) {
        anchor_give(r);
        cm_fx_set(r->voice_tala & 31, r->fx);
    } else if (a_own)
        anchor_give(&a_last.usual);
    cm_line_set(id, r->L, r->d, r->n);
    a_own = r->kalam != 0;
}

static void anchors_load(void)             /* before the settings are applied */
{
    int id, n;
    memset(a_box, 0, sizeof a_box);
    memset(&a_last, 0, sizeof a_last);
    for (id = 0; id < 2; id++) {
        n = plat_store_load(id ? OBJ_PROJ_B : OBJ_PACK, &a_box[id], sizeof a_box[id]);
        if ((n != (int)sizeof a_box[id] && n != (int)offsetof(__typeof__(a_box[id]), more)) || a_box[id].magic != ANCHOR_MAGIC)
            memset(&a_box[id], 0, sizeof a_box[id]);
    }
    n = plat_store_load(OBJ_SCENE1, &a_last, sizeof a_last);
    cm_tone_load(&a_last.tones, n > (int)sizeof a_last.tones ? (int)sizeof a_last.tones : n);   /* (a save from before the anchors too) */
    if ((n != (int)sizeof a_last && n != (int)offsetof(__typeof__(a_last), rest)) || a_last.magic != ANCHOR_MAGIC)
        memset(&a_last.magic, 0, sizeof a_last - sizeof a_last.tones);
    cm_tone_save(&a_last.tones);
    for (id = 0; id < RAGA_N; id++) anchor_check(anchor(id), id);
    anchor_check(&a_last.usual, 0);
}

static void anchors_apply(void)            /* the settings applied: this raga's anchor over them */
{
    int id = cm_get(CP_RAGA);
    const anchor_t *r = anchor(id);
    anchor_t now;
    anchor_take(&now, -1);
    int usual = a_last.usual.kalam != 0;
    a_own = r->kalam || (usual && memcmp(&now, &a_last.usual, (size_t)(now.fx - (uint8_t *)&now)));   /* (no anchor and
                                            * its settings unlike the usual: a raga reset) */
    if (r->kalam) {
        anchor_give(r);
        cm_line_set(id, r->L, r->d, r->n);
    }
    if (!usual) {                          /* (a save cut short left only the raga's: it is not everybody's) */
        if (r->kalam) anchor_factory(&a_last.usual);
        else a_last.usual = now;
    } else if (a_own)
        cm_fx_set(concert_lead(), r->kalam ? r->fx : 0);
}

static int anchor_store(int id)            /* the objects the raga is in (id < 0: all) */
{
    a_box[0].magic = a_box[1].magic = a_last.magic = ANCHOR_MAGIC;
    for (int i = 0; i < 2; i++)
        if ((id < 0 || (id >= A_MORE ? id - A_MORE : id / A_BOX) == i) && plat_store_save(i ? OBJ_PROJ_B : OBJ_PACK, &a_box[i], sizeof a_box[i]) != 0) return -1;
    return plat_store_save(OBJ_SCENE1, &a_last, sizeof a_last);
}

static int anchor_save(void)               /* SAVE: this raga's */
{
    int id = cm_get(CP_RAGA);
    anchor_t *r = anchor(id);
    cm_tone_split(&a_last.tones, concert_lead(), r->kalam ? r->voice_tala & 31 : concert_lead());   /* (other instruments' sounds
                                            * turned meanwhile: the usual ones; but not this raga's own from its last save) */
    anchor_take(r, id);
    cm_line_set(id, r->L, r->d, r->n);
    a_own = 1;
    return anchor_store(id);
}
