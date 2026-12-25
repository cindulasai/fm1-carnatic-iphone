/* SPDX-License-Identifier: GPL-3.0-only */
/* The instrument on a thread of its own, a little ahead of the audio callback. Every call is safe from any thread;
 * fm1h_audio never locks, waits or allocates. */
#pragma once
#include "fm1_native.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { char name[16], value[32]; int options, chosen; } fm1h_enc_t;
typedef struct { char text[16]; int octave; } fm1h_key_t;
typedef struct {
    fm1h_enc_t enc[FM1_NENC];
    fm1h_key_t key[FM1_NKEY];
    fm1_status_t status;
    uint32_t lit_buttons, held_buttons, held_keys;
    uint32_t screen_rev, flash_rev;
    uint32_t dropouts;                  /* audio callbacks that ran out of sound since the start */
    float load;                         /* time spent making sound over the time it lasts, the last second */
} fm1h_view_t;

/* saved: what fm1h_save gave last time (or NULL, 0). Boots and starts the thread; 0 = ok. Once per process. */
int fm1h_start(const uint8_t *saved, size_t len, uint32_t random);
void fm1h_pause(int on);                /* on: the thread sleeps and the audio callback gets silence */
void fm1h_lead(int frames);             /* sound kept ready, 256..4096 (the default 512) */
void fm1h_audio(float *left, float *right, int frames);   /* right NULL: interleaved in left */

void fm1h_button(int b, int down);
void fm1h_key(int k, int down);
void fm1h_turn(int enc, int clicks);
void fm1h_choose(int enc, int option);  /* by its number; the list as it is when the choice arrives */
void fm1h_master(int knob);
void fm1h_release_all(void);

void fm1h_view(fm1h_view_t *v);
int fm1h_screen(uint32_t *rgba, uint32_t *rev);   /* 240 x 240, bytes R G B A; 0: nothing new since *rev */
int fm1h_options(int enc, char (*text)[32], int max);   /* all of an encoder's choices; returns how many */

size_t fm1h_save(uint8_t *out, size_t max);       /* the saved settings, FM1H_SAVE bytes; 0: no room */
#define FM1H_SAVE FM1_SAVE_SIZE
/* A backup put back, and the instrument started afresh with it. 0: not a backup, and nothing changed. */
int fm1h_restore(const uint8_t *saved, size_t len, uint32_t random);
#ifdef __cplusplus
}
#endif
