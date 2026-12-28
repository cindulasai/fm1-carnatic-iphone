/* SPDX-License-Identifier: GPL-3.0-only */
/* Tala: the four talas' structure, and the mridangam's part in them as stroke events.
 *
 * Time is in TICKS, TALA_TPA to an akshara (a beat of the tala). A matra (the nadai's subdivision) is
 * TALA_TPA / gati ticks: 4 matras an akshara (chatusra) in Adi and Rupaka, 2 in the chapu talas, which are counted in
 * their aksharas' halves. Patterns are written in matras and returned in ticks.
 *
 * The theka is generated from the tala's angas with a vocabulary of sollu cells: samam always carries a bass stroke,
 * each anga's start is marked, the cycle's last akshara leads back to samam. A korvai is a phrase played three
 * times with equal gaps after an optional run-in, its last stroke landing exactly on the samam that follows. */
#pragma once
#include <stdint.h>
#include "voices.h"

#define TALA_N 7
#define TALA_TPA 12                       /* ticks an akshara */
#define TALA_MAXA 16                      /* aksharas a cycle, at most */
enum { TALA_ADI, TALA_RUPAKA, TALA_MISRA_CHAPU, TALA_KHANDA_CHAPU, TALA_MISRA_JHAMPA, TALA_KHANDA_TRIPUTA, TALA_ADI2 };
#define TALA_ATA 15                       /* khanda jati ata: a varnam's own tala, never chosen by the knob (beyond the
                                           * practice metronome's numbers, practice.h) */
enum { K_BEAT, K_FINGER, K_WAVE };        /* the kriya: how a listener counts each akshara */

typedef struct {
    const char *name;
    uint8_t aksharas;
    uint8_t gati;                         /* matras an akshara */
    uint8_t nangas;
    uint8_t anga[4];                      /* aksharas in each anga */
    uint8_t kriya[TALA_MAXA];
} tala_t;

typedef struct {
    uint16_t tick;                        /* from the cycle's (or the korvai's) start */
    uint8_t stroke;                       /* VX_MR_* */
    uint8_t vel;                          /* 1..127 */
} stroke_t;

enum { TL_MRIDANGAM, TL_GHATAM, TL_KANJIRA, TL_NPLAYER,   /* the tani's players */
       TL_TAVIL = TL_NPLAYER, TL_TALAM };                 /* the periya melam's (voices.h VX_TV_*, VX_TL_*) */

const tala_t *tala_get(int t);            /* TALA_ATA, or t clamped to 0..TALA_N-1 */
int tala_cycle_ticks(const tala_t *t);    /* aksharas * TALA_TPA */
int tala_matra_ticks(const tala_t *t);    /* TALA_TPA / gati */
int tala_is_bass(int stroke);             /* the stroke sounds the left head (or both) */
const char *tala_sollu(int stroke);       /* "Tha", "Dhi", "Thom" ... (any VX_MR_*, VX_GH_*, VX_KJ_*) */
/* the same sollu on another player's instrument: bass stays bass (tham: the kanjira's bend), open stays open, damped
 * stays damped. A mridangam stroke for TL_MRIDANGAM; anything unknown comes back unchanged. */
int tala_on(int player, int stroke);
int tala_player(int stroke);              /* TL_* of a stroke, -1 for none */
/* one cycle of theka: density 0 (sparse) .. 2 (busy), 3 a faran (every matra struck: the tani's fast run before
 * the mohara); cycle number and seed vary it. Returns the count (<= max). */
int tala_theka(const tala_t *t, uint32_t cycle, int density, uint32_t seed, stroke_t *out, int max);
/* a korvai filling `cycles` (1..4) cycles from a samam and landing on the next samam after them: the landing
 * stroke's tick is cycles * tala_cycle_ticks(t). Returns the count (<= max); *phrase, *gap get its shape (matras). */
int tala_korvai(const tala_t *t, int cycles, uint32_t seed, stroke_t *out, int max, int *phrase, int *gap);
/* the mohara that ends a tani: four cycles from a samam, its last stroke on the last matra, the korvai to follow on
 * the next samam. With a matras a cycle (gati g) and X = (a - 4g) / 2 matras, the cycles run
 * A B A C | A B A C | A B A 1 | A 1 | A D: A the mohara's phrase (X matras, the same each time), B the uruttu (2
 * aksharas, every matra rolled), C a closing figure (2 aksharas), 1 a single stroke's akshara, D the muktayi (4 aksharas:
 * one phrase three times with equal gaps). Returns the count (<= max). */
int tala_mohara(const tala_t *t, uint32_t seed, stroke_t *out, int max);
/* one cycle in tisra nadai, three matras an akshara (4 ticks each) whatever the tala's own nadai: the tani's change of
 * gait. Density 0..2 (clamped); every akshara's first third struck, samam a bass stroke. Returns the count (<= max). */
int tala_tisra(const tala_t *t, uint32_t cycle, int density, uint32_t seed, stroke_t *out, int max);
/* the koraippu: TALA_KORAIPPU cycles of turns, mridangam, ghatam, kanjira in rotation, 3 of a cycle, 4 of half a cycle,
 * then a quarter cycle (gati 4: 4 turns) or one akshara (the chapu talas: 7 or 5 turns). The turns of a step all play
 * one sollu (each answers the last), opening on a bass stroke. tala_turn: the k-th turn's start and length (matras
 * from the koraippu's samam) and player; 0 past the last. tala_koraippu: the strokes of its cycle `cycle` (ticks
 * from that samam), shared by the players in `who` (1 << TL_*), each turn on its instrument; returns the count (<= max). */
/* the ghatam and kanjira accompanying the mridangam's theka (upa-pakkavadyam, in the kriti and the swaras): only
 * where the mridangam strikes (its `n` strokes `mr`, by tick), its sollu on their instruments, softer. The
 * ghatam goes with every stroke on the beat and a third to two thirds of those between (temple: the second tavil,
 * samam and, mostly, each anga's start, busier now and then a stroke off the beat); the kanjira the
 * cycle's last akshara leading back to samam and half or more of the strokes off the beat (temple: a few). The morsing in
 * the kanjira's seat goes with each anga's start, four in five of the other strokes on the beat and a few between.
 * Density 0..2 as the theka's. Returns the count (<= max), by tick. */
int tala_upa(const tala_t *t, const stroke_t *mr, int n, int temple, int morsing, int density, uint32_t cycle,
             uint32_t seed, stroke_t *out, int max);
#define TALA_KORAIPPU 6
int tala_turn(const tala_t *t, int k, int *start, int *len, int *player);
int tala_koraippu(const tala_t *t, int who, uint32_t seed, int cycle, stroke_t *out, int max);
