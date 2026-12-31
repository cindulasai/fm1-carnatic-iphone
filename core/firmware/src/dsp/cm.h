/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1 Carnatic engine: the whole instrument behind one small interface. The app sets parameters, starts and stops
 * the music, passes keys; the audio interrupt calls cm_render(). Raga grammar, tala, the composer and the voices are
 * hidden behind it.
 *
 * Threads: cm_render() runs in the audio interrupt. cm_set/cm_play/cm_key/cm_seed/cm_panic post commands that the
 * render takes at the start of its next block, so they are safe from the main loop. cm_status() reads state the
 * render publishes. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "practice.h"
#include "composer.h"

enum {
    CP_RAGA, CP_TALA, CP_STAGE, CP_KALAM, CP_GAMAKA, CP_VOICE, CP_SRUTI,   /* the panel's knobs */
    CP_TANPURA, CP_MRIDANGAM, CP_LEAD, CP_REVERB,                          /* the mix page */
    CP_NPARAMS
};
enum { ST_AUTO, ST_ALAPANA, ST_TANAM, ST_KRITI, ST_SWARAM, ST_PALLAVI, ST_CONCERT, ST_CONCERT_RTP, ST_CONCERT_RGM, ST_NSTAGES };

typedef struct {
    int16_t lo, hi, def;
    const char *name;                     /* as the screen labels it */
} cm_param_t;

typedef struct {
    uint8_t playing;
    uint8_t closing;                      /* v13: the mangalam asked (1) or sounding (2) */
    uint32_t ends;                        /* mangalams sung to their end (the UI: stopped by itself) */
    uint8_t syl;                          /* v14: the singer's last syllable, its swara's letter ('S' .. 'N'; 0 none yet) */
    uint32_t syls;                        /* v14: syllables sung (kalpanaswaram, the vocal lead) */
    uint8_t stage;                        /* ST_*: the stage sounding now (Auto resolves to one) */
    uint8_t tala_phase;                   /* 0..99 within the current beat */
    uint8_t akshara, aksharas;            /* the beat of the tala cycle now, of how many (0: free time) */
    int8_t swara, octave;                 /* the lead's swara now (index into the raga's notes, -1 none), -1..1 */
    int16_t melody_cents;                 /* sounding lead contour above Sa, including gamaka */
    int8_t acc_swara;                     /* the accompanying violin's swara now (-1 none; the flute lead's, v8) */
    uint32_t acc_strikes;                 /* the violin's bow strokes so far (v8) */
    uint8_t anya;                         /* the swara sounds at its anya sthana (raga_anya_name names it) */
    uint8_t keys_held;                    /* how many of the player's keys are down */
    uint8_t item, form;                   /* the concert: its item now, from 1 (0: none), its CF_* (composer.h) */
    uint8_t raga, tala, kalam;            /* what sounds now: the knobs', or the concert item's (cm_now) */
    uint8_t pct;                          /* the item's pace, of the knob's */
    uint8_t second;                       /* the varnam's second speed: the same beat, twice the notes */
    uint8_t back;                         /* counts the player's lines come back in a concert's last item */
    uint8_t line;                         /* counts the player's lines taken as a theme (send_line) */
    uint8_t lead_src;                     /* who the lead is playing for: 0 none, 1 composer, 2 keys, 3 the answer */
    uint8_t answering;                    /* the lead is answering the player's motif */
    uint8_t solo;                         /* the tani: 0 none, 1 the mridangam (or the faran), 2 the mohara, 3 the
                                           * korvai, 4 the ghatam, 5 the kanjira, 6 the koraippu, 7 tisra nadai;
                                           * the pallavi's phases: 8 niraval, 9 trikalam, 10 its swaras */
    uint32_t strikes;                     /* the lead's articulations so far (a pluck, a new bow, a tongued note); a
                                           * slurred swara (the same bow or breath, the pitch moving on) is none */
    float tanpura[4];                     /* each string's ring, 0..1 */
    uint32_t ev_late;                     /* the composer's events played more than a tick after their time (the
                                           * main loop's composer fell behind): 0, always, is the promise (19.2) */
    uint32_t ev_sum;                      /* a checksum of the composer's events played, in order (19.6) */
    uint8_t ev_ahead;                     /* the composer's events planned and waiting (cm_idle: < 64, 19.3) */
    uint32_t hands[4];                    /* drum treble, bass, ghatam and kanjira attacks */
    uint32_t talam;                       /* the talam's strokes so far (the periya melam's, v10) */
    uint32_t tavil;                       /* the tavil's strokes outside the tala so far (v10) */
    uint8_t melam;                        /* the tavil outside the tala now: 0 none, 1 the opening, 2 anusarippigai
                                           * (the alapana, the tanam), 3 uruttu (the nadaswaram holding a note) */
} cm_status_t;

const cm_param_t *cm_param(int p);        /* NULL out of range */
void cm_param_text(int p, int v, char *buf, int len);   /* the value as the screen shows it */
enum { TN_BACKING = 6, TN_MANDOLIN = 8, TN_CHITRA, TN_SAX, TN_DRONE, TN_HALL, TN_PLAYERS, TN_FX,
       TN_KEYS, TN_VIOLA, TN_SLIDE, TN_JALA, TN_HARMONIUM, TN_FUSION, TN_SWARA, TN_ELECTRIC,
       TN_WOMAN, TN_GIRL, TN_BOY, TN_SYNTH, TN_VOICES };
enum { TN_CHAR, TN_K1, TN_K2, TN_K3, TN_K4, TN_COUNT };
int cm_has_violin(void);
int cm_two_drums(void);                 /* the keyboard: the kanjira rests */
enum { PART_LEAD, PART_VIOLIN, PART_DRONE, PART_HALL, PART_PLAYERS, PART_FX, PART_GROUP, PART_COUNT };   /* PLAYERS: the engine's
                                         * row; the panel's page is GROUP, with the levels (players.h) */
void cm_tone_part(int part);
int cm_part(void);
int cm_hall(void);
int cm_morsing(void);
int cm_violin_level(void);
int cm_mix(void);                       /* the players' preset, 8: the player's own mix */
void cm_mix_set(int i);
const char *cm_who(void);
int cm_absent(void);                    /* turned down to nothing, so not on the stage: bit 0 mridangam, 1 ghatam, 2 kanjira or
                                         * morsing (nadaswaram: tavils, talam), 3 tanpura, 4 violin */
void cm_set_violin_level(int value);
int cm_tone_hi(int k);                   /* 0 for an invalid control */
int cm_tone_get(int k);
void cm_tone_set(int k, int v);          /* current voice, takes effect at the next block */
const char *cm_tone_name(int k);
void cm_tone_text(int k, char *buf, int len);
typedef struct {
    uint32_t magic;
    uint8_t value[2][TN_COUNT];          /* flute, vocal */
    uint16_t sum;
    uint8_t extra[TN_MANDOLIN - 2][TN_COUNT]; /* violin, veena, guitar, nadaswaram */
    uint8_t level[2];                     /* violin behind flute and singer */
    uint8_t scene[TN_VOICES - TN_MANDOLIN][TN_COUNT]; /* append after CTN4 */
} cm_tones_t;
void cm_tone_save(cm_tones_t *t);
void cm_tone_load(const cm_tones_t *t, int bytes);  /* absent or corrupt: defaults */
/* One raga's sound: the lead's row, its backing violin's, the drone, hall, players and effects, the violin's level */
#define CM_FX (6 * TN_COUNT + 1)
void cm_fx_get(int voice, uint8_t v[CM_FX]);
int cm_fx_ok(int voice, const uint8_t v[CM_FX]);
void cm_fx_set(int voice, const uint8_t v[CM_FX]);   /* NULL: the defaults */
void cm_tone_split(cm_tones_t *usual, int voice, int own);    /* the tones now into *usual, but for those two instruments' sounds: as they were */
/* The player's line (main loop only). get: the last played in the raga, or its saved one; 0: none, or let go. set: the
 * raga's saved line, its theme at every start; n 0: none (raga < 0: any line playing let go too) */
#define CM_LINE 16
#ifdef EN_HOST
int cm_line_on(void);                     /* tests: the kriti composed now is on the player's line */
#endif
int cm_line_get(int raga, int8_t L[CM_LINE], uint8_t d[CM_LINE]);
void cm_line_set(int raga, const int8_t *L, const uint8_t *d, int n);

/* A song (song.h): where the music was when REC was pressed, and every move since. While it is recorded, cm_song()'s buffer is
 * the engine's. Marked, or the music stopped, it is a song: .h and the log's two ends. */
#define SONG_BYTES 32512                   /* plat.h PLAT_SONG_MAX */
#define SONG_LOG 32024
#define SONG_MAGIC 0x36474E53u             /* "SNG6": the layout, and the composer that made it (a raga's phrases, a varnam added: a new one) */
typedef struct {
    uint32_t magic, blocks, seed, tp, sum;  /* sum: of the .packed bytes the composer's end begins with */
    uint16_t packed, n, m;                         /* the log's bytes: the moves from its start, the composer's from its end */
    int16_t par[CP_NPARAMS], pr[PR_COUNT];
    uint8_t mem, violin[2], tone[TN_VOICES][TN_COUNT];
} song_head_t;
_Static_assert(offsetof(song_head_t, mem) - offsetof(song_head_t, par) == sizeof(((song_head_t *)0)->par) + sizeof(((song_head_t *)0)->pr) &&
               CP_NPARAMS == 11 && PR_COUNT == 36 && RAGA_N == 154 && (sizeof(comp_t) + 7u) / 8u == 2797 &&
               sizeof(((song_head_t *)0)->tone) == 135, "a song's layout changed: a new SONG_MAGIC, or the kept ones are read wrongly");
typedef struct { song_head_t h; uint8_t log[SONG_LOG]; } song_t;
enum { CM_SONG_OFF, CM_SONG_ROLL, CM_SONG_READY, CM_SONG_PLAY };
typedef struct { uint8_t mode, full, used; uint32_t secs, total, over; } cm_song_t;   /* used: % of the room; over: songs ended */
song_t *cm_song(void);
void cm_song_state(cm_song_t *s);
void cm_song_rec(void);                    /* a song begins now, the music playing */
void cm_song_mark(void);                   /* it ends here; the music goes on */
int cm_song_play(void);                    /* the buffer's song, the music stopped; 0: it plays. Then, once over: */
void cm_song_back(void);                   /* the player's own settings again */

void cm_init(void);
/* A visit preserves the outgoing musical clock. A new selection within
 * a page still uses cm_school, cm_drill or cm_lesson to start a new line. */
enum { CM_CONCERT, CM_GLO, CM_LFO, CM_MENU, CM_REC };
void cm_visit(int page);
void cm_visit_voice(int page,int voice);
void cm_hold(int on);                      /* the lesson paused, or going on */
int cm_held(void);
void cm_pause(int on);
void cm_school(int id,int mode,int ex,int line,int speed,int bpm,int flow);
int cm_book_ex(void);
int cm_book_done(void);
int cm_school_line(void);
int cm_school_phase(void);
void cm_drill(int id,int mode,int set,int row,int bpm,int cents);
void cm_lesson(int phrase);                /* 1..6, zero returns to the concert */
int cm_lesson_step(void);                  /* 0..n-1 listen, n..2n-1 sing back */
void cm_set(int p, int v);                /* clamped to the parameter's range */
int cm_get(int p);
void cm_play(int on);
void cm_key(int semi, int on);            /* a key, in semitones from madhya Sa: the nearest swara */
void cm_swara(int L, int on);             /* a key on a swara: its ladder position (raga.h) */
enum { MEM_OFF, MEM_1, MEM_3, MEM_KEEP, MEM_N };   /* the player's line: only answered, or the theme of 1 or 3 pieces, or until let go */
void cm_memory(int m);
int cm_memory_get(void);
void cm_feel(int f);                      /* FEEL_*: the next concert's feeling or time of day */
int cm_feel_get(void);
enum { BAND_ONE, BAND_RAGA, BAND_WITHIN, BAND_N };       /* the concerts' players: the one chosen; another each raga; several in one */
void cm_band(int m);
int cm_band_get(void);
int cm_home_voice(void);                  /* the player's own instrument while another plays its concert, else -1 */
void cm_phrase(int i);                    /* the lead plays prayoga i (0..5), the arohana (6) or the avarohana (7) */
void cm_seed(uint32_t s);                 /* a new piece */
void cm_panic(void);                      /* everything quiet, now */
void cm_close(void);                      /* v13, Auto playing: the concert closes, the mangalam (Madhyamavati, kalam 60 at
                                           * most), then it stops by itself (ends + 1); elsewhere, or closing: nothing */
void cm_render(int32_t *lr, uint32_t n, uint32_t gain_q12);   /* n stereo frames, 24-bit in int32 */
void cm_idle(void);                       /* the main loop, often, from before the audio starts: the composer
                                           * then plans there, ahead (never in the interrupt) */
void cm_status(cm_status_t *s);
int cm_now(int p);                        /* CP_RAGA, CP_TALA, CP_KALAM as they sound: a concert's item sets its own; else cm_get */
int cm_ok(void);                          /* 1: all audio state finite */

extern int32_t *cm_usb_out;               /* when set: the same frames before MASTER (USB audio) */
extern volatile uint8_t cm_load;          /* the render's load in %, written by the platform */

void cm_auto(int on);
unsigned cm_advance(void); /* packed serial, exercise and row at an automatic turn */
void cm_reply(int degree,int variant);   /* PHRASES: the student's swara; RAGA_NONE a wrong key. Either way it waits */
