/* SPDX-License-Identifier: GPL-3.0-only */
/* The keys play the raga, never a note outside it. Key i is F3 + i (27 keys, F3 .. G5).
 * White keys walk the raga's swaras in order, one swara a key: the C key (madhya C3) is madhya Sa, so the four white
 * keys to its left are mandra; OCT- and OCT+ move a whole raga octave. Black keys play the raga itself: its six
 * prayogas (0..5), its arohana (6) and avarohana (7); the last three do nothing. */
#ifndef FM1_KEYMAP_H
#define FM1_KEYMAP_H
#include "../dsp/raga.h"

static const int8_t KEY_WHITE[12] = {0, -1, 1, -1, 2, -1, 3, 4, -1, 5, -1, 6};   /* from F: the white key's place */
static const int8_t KEY_BLACK[12] = {-1, 0, -1, 1, -1, 2, -1, -1, 3, -1, 4, -1}; /* from F: the black key's place */

/* key i's swara as a ladder position, or -100 - j for black key j */
static inline int key_swara(int i, int octave, const raga_t *g)
{
    int o = i / 12, k = i % 12, L;
    if (KEY_WHITE[k] < 0)
        return -100 - (o * 5 + KEY_BLACK[k]);
    L = o * 7 + KEY_WHITE[k] - 4 + g->n * octave;
    return L < RAGA_LMIN(g) ? RAGA_LMIN(g) : L > RAGA_LMAX(g) ? RAGA_LMAX(g) : L;
}
#endif
