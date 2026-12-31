/* SPDX-License-Identifier: GPL-3.0-only */
/* Raga theory: the ragas' lakshana as data, and the questions the instrument asks of them.
 *
 * A note is a LADDER position L: L = octave * n + i, where i indexes the raga's own notes (0 = Sa) and octave is
 * -1 mandra, 0 madhya, 1 tara. Moving along the ladder by one is moving to the next raga note, so a phrase built on the
 * ladder can never leave the raga. Pitch anchors are just-intonation cents above madhya Sa (SPEC Decision 5).
 *
 * Gamakas are pitch contours over a note: breakpoints in cents relative to the note's anchor, joined by cosine
 * curves. Their extremes are always the note's own anchor or another note of the raga; Sa and Pa (prakriti swaras)
 * are never oscillated. */
#pragma once
#include <stdint.h>
/* the score's big tables: in pool RAM, leaving main RAM for the audio and composer threads */
#ifndef EN_HOST
#define SCORE_POOL __attribute__((section(".pool")))
#else
#define SCORE_POOL
#endif

#define RAGA_N 154
#define RAGA_VARALI 96
#define RAGA_MADHYAMAVATI 14               /* the concert's closing raga (v13: the mangalam); the table is never reordered */
#define RAGA_AHIRI 107                      /* no ragam-tanam-pallavi in these two (docs/RTP_RESEARCH.md) */
#define RAGA_PUNNAGAVARALI 108
#define RAGA_MAXN 7                       /* notes in a raga's octave, at most */
#define RAGA_NPRAY 6                      /* signature phrases (prayogas) a raga carries */
#define RAGA_MAXPH 12                     /* notes in a prayoga, at most */
#define RAGA_NONE (-128)                  /* no neighbouring note (a phrase's first or last) */
#define RAGA_LMIN(r) (-2 * (r)->n)        /* the ladder's ends: two octaves either way of madhya Sa */
#define RAGA_LMAX(r) (2 * (r)->n)
#define RAGA_NMOVES (4 * RAGA_MAXN + 1)   /* moves from a note, at most (every ladder position) */
#define RAGA_RMAX 64                      /* moves a raga_reach table looks ahead */

enum { S_SA, S_R1, S_R2, S_G2, S_G3, S_M1, S_M2, S_PA, S_D1, S_D2, S_N2, S_N3 };   /* swarasthanas (semitone slots) */
enum { GK_PLAIN, GK_KU, GK_KL, GK_NU, GK_MV };   /* plain; kampita with the upper / lower neighbour; nokku from above;
                                                    always moving between two focal pitches (raga_moving) */

typedef struct {
    const char *name;                     /* as the screen shows it */
    const char *kind;                     /* "MELA 8" or "JANYA OF 29" */
    uint8_t n;                            /* notes in an octave (5..7) */
    uint8_t sthana[RAGA_MAXN];            /* each note's swarasthana, S_* (ascending) */
    int16_t cents[RAGA_MAXN];             /* each note's anchor, cents above Sa */
    uint8_t gamaka[RAGA_MAXN];            /* each note's ornament, GK_* */
    uint8_t nyasa;                        /* bit i: note i may end a phrase */
    uint8_t jiva;                         /* bit i: note i is a life note (dwelt on, ornamented even when light) */
    const char *prayoga[RAGA_NPRAY];      /* signature phrases in swara letters: ' tara, , mandra ("N, S R G") */
    const char *aro, *ava;                /* arohana and avarohana, Sa to tara Sa (and back), in the same letters */
} raga_t;

/* Movement. A raga whose arohana or avarohana turns back on itself (vakra: Begada "S G R G M P D P S'"), or whose two
 * lines use different swaras (Saveri: no Ga, Ni going up), moves only as they do: from one note to the next only where the two follow each other in the arohana or the avarohana, in any
 * octave. Any other raga moves a step or two along the ladder (a skip). Never to the same note. */
typedef struct { uint32_t m[RAGA_RMAX + 1]; } raga_reach_t;   /* m[k]: where the target is k moves away (raga.c) */

#define GK_MAXPT 40
typedef struct {
    uint8_t n;                            /* breakpoints */
    float t[GK_MAXPT];                    /* 0..1 of the note's duration, ascending; t[0] = 0 */
    float c[GK_MAXPT];                    /* cents relative to the note's anchor */
} gamaka_t;

const raga_t *raga_get(int r);            /* r clamped to 0..RAGA_N-1 */
int raga_clampl(const raga_t *g, int L);  /* L clamped to the ladder's ends */
int raga_note(const raga_t *g, int L);    /* the note index, 0..n-1, of ladder position L */
int raga_octave(const raga_t *g, int L);  /* its octave, -2..2 */
float raga_cents(const raga_t *g, int L); /* its anchor, cents above madhya Sa */
int raga_snap(const raga_t *g, int semi); /* the ladder position nearest semitone `semi` (from madhya Sa); tie: lower */
int raga_is_nyasa(const raga_t *g, int L);
int raga_is_jiva(const raga_t *g, int L);
const char *raga_swara_name(const raga_t *g, int L);   /* "Sa", "Ri1", "Ga3" ... */
/* the contour for note L between prev and next (RAGA_NONE at a phrase's ends), lasting dur_ms, at gamaka depth 0..100,
 * an akshara lasting beat_ms (0: free time). Rules and their evidence: raga.c, docs/GAMAKA_RESEARCH.md */
void raga_gamaka(const raga_t *g, int prev, int L, int next, int dur_ms, int depth, int beat_ms, gamaka_t *out);
/* the same, joined to the pitch the previous note really ended on (from_c: cents above madhya Sa; < -1e8: its anchor) */
void raga_gamaka_join(const raga_t *g, int prev, float from_c, int L, int next, int dur_ms, int depth, int beat_ms,
                      gamaka_t *out);
/* 1 for a swara always in motion (Todi Ga2, Ni2; Kalyani Ni3), with the pitches it turns at (cents above madhya Sa) */
int raga_moving(const raga_t *g, int L, float *lo, float *hi);
float raga_gamaka_at(const gamaka_t *k, float t);      /* the contour's cents at t (0..1) */
/* prayoga i (0..RAGA_NPRAY-1) as ladder positions into out (<= max); returns the count, 0 for none */
int raga_prayoga(const raga_t *g, int i, int8_t *out, int max);
/* anya swaras: a swara from outside the raga, sung only in the phrases that carry it [docs/GAMAKA_RESEARCH.md].
 * Attested phrase i (0..RAGA_NANYA-1) as ladder positions into out (<= max), mark[j]: RAGA_AP (a note of the phrase),
 * RAGA_AS (the anya swara: sounds at raga_anya_cents) or RAGA_AN (beside it: sung plain, its gamaka would touch the swara
 * displaced); returns the count, 0 for none (every raga but Anandabhairavi and Begada) */
#define RAGA_NANYA 3
enum { RAGA_AP = 1, RAGA_AS, RAGA_AN };
int raga_variant(const raga_t *g,int prev,int l,int next);
int raga_anya(const raga_t *g, int i, int8_t *out, uint8_t *mark, int max);
float raga_anya_cents(const raga_t *g, int L);    /* the anya sthana at L's place (its octave); raga_cents where none */
const char *raga_anya_name(const raga_t *g, int L);   /* "Ga3"; the swara's own name where none */
/* the arohana (down 0) or avarohana (down 1) as ladder positions into out (<= max); returns the count */
int raga_phrase_variant(const raga_t *g,const int8_t *notes,int n,int i);
int raga_phrase_key(const raga_t *g,const int8_t *notes,int n,int i);
const char *raga_phrase_name(const raga_t *g,const int8_t *notes,int n,int i);
int raga_scale(const raga_t *g, int down, int8_t *out, int max);
int raga_vakra(const raga_t *g);          /* 1: the raga moves only as its arohana and avarohana do */
int raga_graha(const raga_t *g);          /* the note index an alapana may open on (Madhyamavati: Ma), -1 none */
int raga_janta(const raga_t *g);          /* 1: its alapana sings janta pairs in a descent (Abhogi) */
int raga_ok(const raga_t *g, int a, int b);   /* 1: a move from ladder position a to b is the raga's (both on the ladder) */
int raga_prayoga_ok(const raga_t *g, int a, int b);   /* raga_ok, or a move only a prayoga makes: Saveri's Dha -> Ma
                                                  (its panchama-varja line, "N D M G R S") */
int raga_moves(const raga_t *g, int L, int8_t *out);   /* the moves from L, ascending, into out[RAGA_NMOVES]; count */
void raga_reach(const raga_t *g, int to, raga_reach_t *R);   /* fill R for the target `to` (off the ladder: never) */
int raga_can(const raga_t *g, const raga_reach_t *R, int from, int k);   /* 1: exactly k moves lead from `from` to the
                                                                            target (k 0: from is the target) */
