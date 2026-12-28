/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1 Carnatic as a native library: the firmware's own app and engine (firmware/, copied by sync.sh) on a simulated
 * panel, screen and flash. No emulator, so no JIT is needed.
 *
 * One instance per process. Nothing here locks: call everything from one thread, or hold one lock (fm1_host.c does). */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define FM1_RATE 44100
#define FM1_BLOCK 256                   /* frames per fm1_run */
#define FM1_SCREEN 240                  /* pixels a side */
#define FM1_NBTN 14
#define FM1_NKEY 27
#define FM1_NENC 7
#define FM1_FLASH_SIZE (1u << 20)

/* the panel, by printed label */
enum { FM1_FX, FM1_SEL, FM1_ENV, FM1_LFO, FM1_EDIT, FM1_GLO, FM1_HOME, FM1_SAVE, FM1_ARP, FM1_SEQ, FM1_PLAY, FM1_REC,
       FM1_OCTDN, FM1_OCTUP };
enum { FM1_SELECT, FM1_ALGORITHM, FM1_PRESETS, FM1_K1, FM1_K2, FM1_K3, FM1_K4 };

/* The flash, 1 MiB, erased (0xFF) at start: put saved sectors here before fm1_boot; fm1_flash_rev moves on each write. */
uint8_t *fm1_flash(void);
uint32_t fm1_flash_rev(void);

/* The settings as one file, the same on every device: fm1_save writes FM1_SAVE bytes; fm1_load puts them back, before
 * fm1_boot. It takes any bytes at all: 0 when they are not such a file (then nothing changes). What is in the file is
 * checked again, object by object, by the firmware's own CRCs and limits as it loads. */
#define FM1_SAVE_SIZE (4u + 56u * 4096u)
void fm1_save(uint8_t out[FM1_SAVE_SIZE]);
int fm1_load(const uint8_t *in, size_t len);

void fm1_boot(uint32_t random);         /* power on; the number picks the raga of a first start */
void fm1_button(int b, int down);
void fm1_key(int k, int down);          /* 0..26: F3..G5 */
void fm1_turn(int enc, int clicks);     /* + = clockwise */
void fm1_master(int knob);              /* 0..1023 */
void fm1_release_all(void);
void fm1_run(float *lr);                /* the next FM1_BLOCK stereo frames, -1..1, and the UI's time with them */

const uint16_t *fm1_screen(void);       /* 240 x 240, RGB565 in the machine's byte order; call after fm1_run */
uint32_t fm1_screen_rev(void);          /* moves when the screen was drawn on */
uint32_t fm1_lit_buttons(void);
uint32_t fm1_lit_keys(void);

typedef struct {
    int playing;                        /* the concert */
    int swara_key;                      /* the white key of the lead's note now, -1 none */
    int akshara, aksharas;              /* the beat now, of how many (0: free time) */
} fm1_status_t;
void fm1_status(fm1_status_t *s);

/* What each encoder does on the page now. name "" when it does nothing. value "" when the screen shows it instead. */
void fm1_enc_label(int enc, char name[16], char value[32]);
/* The choices of an encoder that picks from a list: how many (0: not a list now), which is chosen, each one's text.
 * Choosing j is fm1_turn(enc, j - chosen). */
int fm1_enc_options(int enc, int *chosen);
void fm1_enc_option(int enc, int j, char text[32]);
/* What key k plays: a swara ("Ga3", dots for the octave in *octave: -2..2), or a phrase ("PHRASE 1", *octave 9); "" none */
void fm1_key_label(int k, char text[16], int *octave);

#ifdef __cplusplus
}
#endif
