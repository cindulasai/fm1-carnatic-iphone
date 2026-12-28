/* SPDX-License-Identifier: GPL-3.0-only */
/* Composer: the music itself, as a stream of timed note (and later stroke) events.
 *
 * ALAPANA follows the classical stages: akshiptika (the raga named by its signature phrases, madhya Sa to tara Sa),
 * ragavardhani (four stages, each opening a higher note as its frontier and resting on the raga's nyasa notes; the
 * first visits the mandra register), sthayi (the climb to the climax around tara Sa) and makarini (brisk sweeps down
 * the range, ending on madhya Sa held long). TANAM is madhyama kala on a steady half-akshara pulse: motifs grouped in
 * threes, fours, fives and sevens, each group accented, sequenced up or down the raga, each phrase resting on a
 * nyasa; it rises to tara Sa and returns.
 *
 * In TALA (kriti, swaram), the mridangam keeps the theka, a bass stroke on every samam. KRITI: a theme (pallavi-like
 * line) of two cycles from the eduppu (samam, or in Adi now and then half an akshara after it), sung twice, then three
 * progressive sangatis (each elaborating the last, keeping the theme's first and last swara), each sung twice.
 * SWARAM (kalpanaswaram): rounds of the theme's opening, then swaras ½, ½, 1, 1, 2, 2 cycles long, each ending
 * exactly at the eduppu on a swara next to the theme's first, where the theme resumes; rounds of a cycle or more
 * carry one of the raga's prayogas; the last round ends in the lead's korvai (a phrase of 3-5 swaras stepping onto
 * the landing swara, its last held an akshara, sung three times to the eduppu) which the mridangam plays with it; the
 * line resumes at the eduppu; then the TANI AVARTANAM: the lead rests while the mridangam plays alone from the next
 * samam, its theka growing busier cycle by cycle to a faran, then the MOHARA (tala.h, four cycles), then the korvai
 * landing on samam; the theme is sung once more and the piece closes on Sa.
 * PALLAVI (as in a ragam-tanam-pallavi): a line of one cycle from its eduppu (samam, or 1/2, 1, 1 1/2 aksharas after
 * it), the purvangam rising to the arudi (a nyasa held 1 to 2 aksharas from the start of the tala's second anga), the
 * uttarangam returning to the eduppu; sung twice; then niraval (three statements: the line's rhythm and arudi, new
 * swaras, reaching higher), trikalam (the line at half speed, as composed, at double speed twice, in tisra three
 * times: 6 cycles, the tala keeping its pace), kalpanaswarams (the short rounds in the uttarangam's place) to the
 * eduppu, the line, the tani, the line, Sa. The mridangam marks every statement's eduppu and arudi.
 * Auto: alapana, tanam, kriti, swaram, tani, mohara, korvai, final theme, Sa; then a new piece.
 *
 * Every note is a ladder position of the selected raga (raga.h), so every note belongs to the raga by construction.
 * Time is in ticks, TALA_TPA (12) to an akshara at the kalam (aksharas a minute): a tick lasts 5000 / kalam ms. */
#pragma once
#include <stdint.h>
#include "raga.h"
#include "tala.h"

enum { CS_AUTO, CS_ALAPANA, CS_TANAM, CS_KRITI, CS_SWARAM, CS_PALLAVI, CS_N, CS_CONCERT = CS_N, CS_CONCERT_RTP, CS_CONCERT_RGM };   /* the stage knob (cm.h ST_*,
    * same order); the first CS_N stay in one raga */
enum { EV_NOTE, EV_STROKE, EV_END, EV_ITEM, EV_TALA, EV_RAGA };   /* EV_ITEM: the concert's next item (its raga in vel, its tala in depth, its
    * kalam's percent of the knob's in stroke, its CF_* in part, its number in section; accent: the player's line in it) */
/* The concert (CS_CONCERT; docs/CONCERT.md): a varnam as composed, a brisk kriti, a slower one after an alapana, the main
 * piece in the knobs' raga and tala (Auto's arc), two light ones, the mangalam. Each in its own raga and tala, unlike the
 * one before; the supporting ragas are those whose phrases are set by hand */
/* CS_CONCERT_RTP: the same concert, its main piece a ragam-tanam-pallavi (docs/RTP_RESEARCH.md): after the tanam the pallavi
 * in place of the kriti, in every raga comp_rtp allows */
/* CS_CONCERT_RGM: the same, with ragamalika swaras (docs/RAGAMALIKA_RESEARCH.md): after the main raga's swaras three others,
 * each its swaras first, then the line in it; back through them in reverse; the koraippu and korvai in the main raga again.
 * EV_RAGA: from here the notes are in the raga in vel (the drone stays) */
#define COMP_RGM 3
enum { CF_NONE, CF_VARNAM, CF_BRISK, CF_SLOW, CF_MAIN, CF_LIGHT, CF_MANGALAM, CF_N };
typedef struct { uint8_t raga, tala, form, pct; } comp_item_t;
#define COMP_SET 8
#define COMP_MG_KALAM 60                  /* the mangalam's: slow, the close [docs/V13_MANGALAM.md] */
#define COMP_VN_KALAM 70                  /* the varnam's pace at most: its second speed is eight swaras a beat */
static inline int comp_pace(int kalam, int form, int pct)   /* the knob's kalam as a concert's piece takes it */
{
    int v = kalam * pct / 100, top = form == CF_VARNAM ? COMP_VN_KALAM : form == CF_MANGALAM ? COMP_MG_KALAM : 120;
    return v < 40 ? 40 : v > top ? top : v;
}
   /* EV_END: the mangalam over, the concert ends (v13; after it, more of the same) */
enum { PT_AKSHIPTIKA, PT_VARDHANI, PT_STHAYI, PT_MAKARINI, PT_TANAM, PT_THEME, PT_SANGATI, PT_SWARA, PT_THEKA,
       PT_KORVAI, PT_CLOSE, PT_ANSWER, PT_UNISON, PT_TANI, PT_MOHARA, PT_TISRA, PT_GHATAM, PT_KANJIRA, PT_KORAIPPU,
       PT_NIRAVAL, PT_TRIKALAM, PT_UPA };
/* PT_UPA: the ghatam and kanjira accompanying, softly, in the kriti, swaras and pallavi (v5), and with the mridangam
 * on each statement's last swara of the lead's korvai. PT_UNISON: the mridangam with the lead's korvai. The tani: PT_TANI (the mridangam alone; the faran, all three),
 * PT_TISRA (the mridangam in tisra nadai), PT_GHATAM, PT_KANJIRA (each alone), PT_KORAIPPU (the turns), PT_MOHARA and
 * PT_KORVAI (all three) */

typedef struct {
    int stage;                            /* CS_* */
    int raga;                             /* 0..RAGA_N-1 */
    int tala;                             /* 0..TALA_N-1 */
    int kalam;                            /* aksharas a minute, 40..120 */
    int gamaka;                           /* depth 0..100 */
} comp_cfg_t;

typedef struct {
    uint32_t at;                          /* tick from the composer's start */
    uint16_t dur;                         /* ticks the note lasts, >= 1 */
    uint8_t kind;                         /* EV_NOTE | EV_STROKE */
    uint8_t stage;                        /* the stage playing: CS_ALAPANA.. (never CS_AUTO) */
    uint8_t part;                         /* PT_* */
    uint8_t section;                      /* the section of the stage's plan, from 0 */
    int8_t L;                             /* the note's ladder position (raga.h) */
    int8_t prev, next;                    /* its neighbours in the phrase, RAGA_NONE at the phrase's ends */
    uint8_t vel;                          /* 1..127 */
    uint8_t depth;                        /* gamaka depth 0..100 */
    uint8_t stroke;                       /* EV_STROKE: VX_MR_*; a singer's tanam note: its syllable (vx_tanam_syll),
                                           * '-' carried on; else 0 */
    uint8_t accent;                       /* tanam: a group's first note; swaram: a mora phrase's first note */
    uint8_t end;                          /* the last note of a phrase (a nyasa) */
    uint16_t piece;                       /* which piece (Auto) or round of the stage, from 0 */
    uint8_t anya;                         /* in an anya swara's phrase (raga_anya): RAGA_AP, RAGA_AS, RAGA_AN; else 0 */
    uint8_t janta;                        /* the second of a janta pair: the swara sung again (raga_janta; v7) */
    uint8_t acc;                          /* 1: the accompanying violin's note (cfg.acc; the player starts it 50 ms
                                           * after its tick: docs/VIOLIN_RESEARCH.md; comp_accompany); 0: the lead's */
    uint8_t half;                         /* a varnam's second speed, finer than a tick: 1 it starts half a tick after
                                           * `at`, 2 it lasts half a tick more than `dur`; 4 it is of that speed; else 0 */
} comp_ev_t;

#define COMP_Q 448                        /* a varnam's cycle in Ata, second speed: 112 swaras, the violin's too, the strokes */
#define COMP_IT_VIOLIN 0x40                 /* an item's arg (iarg): the violin's turn (v8); a note's section is its item */
#define COMP_ECH 64                       /* the violin's echoes waiting, at most */
#define COMP_PLAN 12
#define COMP_LINE 96
#define COMP_NB 320
#define COMP_ITEMS 64
#define COMP_USED 24                      /* ideas an alapana remembers */
#define COMP_UN 48                        /* the mridangam's strokes with the lead's korvai, at most */
typedef struct { int8_t L[COMP_LINE]; uint8_t d[COMP_LINE]; int n; } comp_line_t;   /* a tala line: notes, ticks */
typedef struct {
    uint32_t rng, now;
    uint16_t piece;
    comp_cfg_t cfg;
    int stage, sec, phrase, nsec, last;
    struct { uint8_t part, nph; int8_t lo, hi; } plan[COMP_PLAN];
    comp_ev_t q[COMP_Q];
    int qmax;                             /* the queue's deepest (tests: never full) */
    int acc;                              /* comp_accompany */
    int temple;                           /* comp_accompany 2: the periya melam */
    int duo;                              /* comp_accompany 3: the violin and two drums, no kanjira */
    int muted;                            /* comp_accompany's drums that take no solo: 1 << TL_* */
    int morsing;                          /* comp_accompany + 4: the morsing in the kanjira's seat */
    int sung;                             /* comp_voice: a singer, whose tanam has syllables */
    int fluid;                            /* comp_voice: the flute's or the violin's phrasing (v12) */
    int mangalam, done;                   /* comp_mangalam: the concert's close playing; over (EV_END from then on) */
    /* the violin (v8; acc): its own random stream, so the lead is the lead without it; its alapana echoes, waiting
     * for their time; its own alapana after the lead's */
    uint32_t vrng;
    comp_ev_t ech[COMP_ECH];
    int en, emax;                         /* (emax: the most waiting; tests) */
    uint32_t ech_end, ll_end;             /* the echoes' end; the end of the lead's last note given out */
    int8_t ll_L;                          /* that note */
    uint32_t kr_at;                       /* the nadaswaram's last karvai: its tick (0xFFFFFFFF: none yet) */
    uint8_t vturn;                        /* 1: the violin's alapana */
    uint8_t vswara;                       /* 1: the violin's swara round */
    uint8_t vnote;                        /* 1: note() gives the violin's notes (its swara rounds, its niravals) */
    uint32_t al_t0, vt_end;               /* the lead's alapana from; the violin's to end by */
    int qh, qn;
    /* in tala */
    comp_line_t theme, sang;
    comp_line_t user;                     /* the player's line from the keys (d: half aksharas), for user_raga's themes */
    int user_raga;
    int user_keep, user_sung;             /* pieces the line is kept for (0: until let go); sung so far */
    comp_cfg_t ask;                       /* the concert: the knobs (cfg: what sounds) */
    comp_item_t set[COMP_SET], past[COMP_SET];   /* past: the concert before's, so the next is another */
    uint64_t vsung;                       /* the varnams sung, a bit each, and the last of them */
    uint8_t vlast;
    uint8_t feel;                         /* FEEL_*: the next concert's */
    uint8_t sang_own;                     /* the sangatis carry a turn of the idea */
    uint8_t heard[RAGA_N];                /* how often each raga has been in a concert: the least heard come first */
    /* a concert's growing ideas: the alapana's idea now (its swaras, its lengths, the ways it has been sung), and the
     * piece's first, which its kalpanaswaram takes up again */
    int8_t mt[8], idea[8];
    int mt_ms[8], mtn, mt_ways, mt_n, nidea;
    uint32_t used[COMP_USED];             /* the ideas this alapana has had (their swaras, packed), the latest kept */
    int nused;
    int nset, si, form;                   /* its items; the one now; its CF_* (CF_NONE: no concert) */
    int user_on;                          /* the piece now was begun with the line */
    uint32_t g0, grid, t_at, kv_at, close_at, tseed, cycle;   /* g0: the first samam; grid: the next cycle's samam */
    int eduppu, nitem, item, sang_k, kv_cyc, dens, ist;
    uint8_t it[COMP_ITEMS], iarg[COMP_ITEMS], istage[COMP_ITEMS];
    comp_ev_t nb[COMP_NB];                /* the lead's notes built ahead of the cycles */
    int nbn;
    uint32_t tn_at, mh_at;                /* the tani's first samam, the mohara's */
    int tn_rep;                           /* each solo's cycles, times this (a concert's main piece) */
    int tn_cyc;                           /* the tani's cycles before the mohara (0: none): mridangam 4 (2 in tisra),
                                           * ghatam 2, kanjira 2, koraippu TALA_KORAIPPU, the faran 1 */
    uint32_t un_lo, un_hi, un_at[COMP_UN];     /* the lead's korvai: its span (no theka in it), the mridangam's strokes */
    uint8_t un_st[COMP_UN], un_vel[COMP_UN];
    int un_n;
    comp_line_t nir[3];                   /* the pallavi: its niravals (pl_nn of them: 3, or fewer where the raga's
                                           * walks allow no more unlike the others) */
    int anya_n;                           /* the alapana's anya phrases so far (at most 2) */
    uint8_t rgm[COMP_RGM + 1];            /* the ragamalika: the main raga, then the others (their lines in nir, the main one's
                                           * in sang: both are done with by then) */
    uint8_t bare;                         /* a swara round straight off, the line not sung before it */
    int pl_ar, pl_open, pl_last, pl_nn;          /* its arudi's index in the line; ticks to the arudi's end; the statement
                                           * before's last swara (making the niravals) */
} comp_t;

/* What one piece leaves to the next: the varnams sung, how often each raga was heard, the last concert's items. All else
 * is the piece's own: comp_fresh leaves only that, so that a song (song.h) can begin as it began. */
typedef struct {
    uint64_t vsung;
    uint8_t vlast, heard[RAGA_N];
    comp_item_t set[COMP_SET];
} comp_evening_t;
void comp_evening(const comp_t *c, comp_evening_t *e);
void comp_fresh(comp_t *c, const comp_evening_t *e);
void comp_init(comp_t *c, uint32_t seed);          /* Auto, Kharaharapriya, Adi, kalam 70, gamaka 50 */
int comp_config(comp_t *c, const comp_cfg_t *cfg);  /* clamped; a new stage or raga (or a new tala in tala) starts
                                                       that stage afresh: returns 1 then */
void comp_accompany(comp_t *c, int on);   /* 1: the accompanying violin's notes (acc) join the lead's (v8); 2: the
                                           * periya melam (v10): the second nadaswaram's (acc: its own alapana turns,
                                           * the song in unison, swaras traded; no echoes), the tani the tavil's alone
                                           * (no ghatam, kanjira, koraippu); 3: the violin and two drums, no
                                           * kanjira; + 4: the morsing in the kanjira's seat, on the mridangam's
                                           * syllables all through the song; + 8, 16, 32: the mridangam, ghatam,
                                           * kanjira muted: another drum takes their solos, with none no tani */
void comp_voice(comp_t *c, int voice);   /* the lead (voices.h VX_*): the flute's and the violin's alapana phrased as
                                           * theirs (v12): short holds, the breath or the bow parting notes */
void comp_next(comp_t *c, comp_ev_t *ev);           /* the next event, in time order (never fails) */
/* A concert's feeling or time of day (docs/FEELING.md): its ragas are those the sources give for it, as far as they go. */
enum { FEEL_ANY, FEEL_MORNING, FEEL_EVENING, FEEL_JOY, FEEL_PEACE, FEEL_LOVE, FEEL_TENDER, FEEL_N };
void comp_feel(comp_t *c, int feel);      /* from the next concert planned on */
int comp_feel_known(int raga);           /* a source names its feeling: 1, its hour: 2; else by likeness */
int comp_feels(int feel, int raga);       /* 1: it is one of its ragas */
int comp_feel_main(int feel, int raga, int rtp, uint32_t seed);   /* a main raga for it, not `raga` (rtp: one that a pallavi suits) */
int comp_rtp(int raga);                    /* a ragam-tanam-pallavi suits it (docs/RTP_RESEARCH.md) */
int comp_unlike(int a, int b);            /* how far apart two ragas sound, 0.. */
void comp_mangalam(comp_t *c);   /* v13, the concert's close: after a breath, the line in Madhyamavati at kalam 60 at most,
                                  * twice, its closing statement, Sa held to the samam; then EV_END, 2 s on. The tala,
                                  * gamaka, lead and accompanists as configured; a later comp_config may restart it */
int comp_ticks(int kalam, int ms);                  /* ms to ticks at the kalam, >= 1 */
/* the lead's answer to a motif the player played (n ladder positions, the first 8 used): the motif as played, the
 * same contour sequenced a step on (twice for a short motif, as the range allows), then a walk to a nyasa held two
 * aksharas. Notes only (PT_ANSWER), timed from 0 on the half-akshara pulse; returns the count (<= max, 0 for none). */
int comp_develop(comp_t *c, const int8_t *motif, int n, comp_ev_t *out, int max);
/* the player's line (L, each swara's length in half aksharas): the theme of the next kriti or swaram in that raga, made
 * the raga's (its moves, a resting note to close) and fitted to two cycles; its turns come into the kalpanaswaram too.
 * n < 3 forgets it, and so does the end of its user_keep'th piece. comp_init keeps it */
void comp_adopt(comp_t *c, const int8_t *L, const uint8_t *d, int n, int raga);
