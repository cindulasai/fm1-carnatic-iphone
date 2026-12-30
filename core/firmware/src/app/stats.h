/* SPDX-License-Identifier: GPL-3.0-only */
/* What the player has heard and practised, in minutes, for MY MUSIC (stats_ui.h). It stays in the unit: nothing sends it.
 * Flash: the counts lie after the settings in OBJ_PROJ. New minutes go as notes beside OBJ_SCENE2, without an erase, so the
 * music never stops for them; the next save that erases anyway takes them into the counts. */
enum { S_RAGA, S_VOICE=200, S_TALA=232, S_SHOW=296, S_PART=312, S_LESSON=328, S_MISC=360, STAT_N=368 };   /* (room for more of each) */
enum { SHOW_AUTO, SHOW_PART, SHOW_CONCERT, SHOW_RTP, SHOW_RGM, SHOW_SONG, SHOW_DRONE, SHOW_TALAM, SHOWS };
enum { LESSON_BOOK=S_MISC-S_LESSON-1 };
enum { M_TOTAL, M_KEYS, M_ENDS };          /* all minutes; those with a key played; concerts heard to the end */
_Static_assert(RAGA_N<=S_VOICE && VX_NLEAD<=S_TALA-S_VOICE && TALA_ATA<S_SHOW-S_TALA,"a place for each");
#define STAT_MAGIC 0x31545453u             /* "STT1" */
#define STAT_NOTE 0x3200u                  /* a note: this + 8 times which + how many less 1 */
#define STAT_FRESH 0x3D80u                 /* this + the round: the first note after an erase. Counts of another round took none of its notes */
#define STAT_ROUNDS 128u
_Static_assert(STAT_NOTE+8*STAT_N<=STAT_FRESH && STAT_FRESH+STAT_ROUNDS<=0x4000u,"between practice_note's other notes");
static struct { settings_t set; uint32_t magic; uint16_t n[STAT_N]; uint32_t taken, round, sum; } stat_box EN_POOL;   /* set: as saved, not as now */
static uint8_t stat_new[STAT_N] EN_POOL;   /* counted in stat_box.n, not in the flash yet */
static uint32_t stat_noted;                /* the notes in the flash; the first stat_box.taken are in its counts already */
static uint8_t stat_dirty;

static uint32_t stat_sum(void)
{
    uint32_t h=2166136261u;
    for (int i=0;i<STAT_N;i++) h=(h^stat_box.n[i])*16777619u;
    return ((h^stat_box.taken)*16777619u^stat_box.round)*16777619u;
}
static void stat_clear(void)
{
    memset(stat_box.n,0,sizeof stat_box.n);
    memset(stat_new,0,sizeof stat_new);
    stat_dirty=0;
}
static void stats_load(void)               /* with the settings; the notes come next (practice_note) */
{
    memset(&stat_box,0,sizeof stat_box);
    int n=plat_store_load(OBJ_PROJ,&stat_box,sizeof stat_box);
    if (n!=(int)sizeof stat_box || stat_box.magic!=STAT_MAGIC || stat_box.sum!=stat_sum()) stat_clear(), stat_box.taken=stat_box.round=0;
    memset(stat_new,0,sizeof stat_new);
    stat_noted=stat_dirty=0;
}
static int stats_store(void)
{
    stat_box.magic=STAT_MAGIC;
    stat_box.taken=stat_noted;
    stat_box.sum=stat_sum();
    int rc=plat_store_save(OBJ_PROJ,&stat_box,sizeof stat_box);
    if (!rc) memset(stat_new,0,sizeof stat_new), stat_dirty=0;
    return rc;
}
static void stat_put(int i,int n) { stat_box.n[i]=(uint16_t)(stat_box.n[i]+n>65535?65535:stat_box.n[i]+n); }
static void stat_add(int i)
{
    stat_put(i,1);
    if (stat_new[i]<255) stat_new[i]++;
    stat_dirty=1;
}
static void stat_heard(uint32_t v)         /* a note read back */
{
    uint32_t k=v-STAT_NOTE;
    if (v>=STAT_FRESH) {
        if (v-STAT_FRESH!=stat_box.round) stat_box.taken=0, stat_box.round=v-STAT_FRESH;
        stat_noted=0;
    }
    else if (k<8*STAT_N && ++stat_noted>stat_box.taken) stat_put((int)(k/8),(int)(k%8)+1);
}
