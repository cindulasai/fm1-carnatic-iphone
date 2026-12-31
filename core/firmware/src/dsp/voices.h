/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1 Carnatic voices: every sound the instrument makes, physically modelled, float only (fastmath.h, no libm).
 *
 *   TANPURA     four plucked strings (Pa, Sa, Sa, mandra Sa) with a jawari bridge: a signal-dependent string
 *               length makes the buzz bloom and fade as each string rings.
 *   LEAD        veena, violin, flute, acoustic guitar or nadaswaram (VX_VEENA ..), one at a time, following a gamaka
 *               pitch contour.
 *   MRIDANGAM   modal strokes on a harmonic right head tuned to Sa and a bass left head.
 *   GHATAM      a clay shell's inharmonic modes and the pot's air (a Helmholtz resonator) near madhya Sa.
 *   KANJIRA     a membrane's modes, bent by the left hand, with a pair of jingles.
 *   TEMPLE      the periya melam: the ottu (a drone reed, the nadaswaram's), the tavil (two heads' measured modes),
 *               the talam (a pair of bronze cymbals).
 *   SPACE       a small hall (four-line feedback delay network) on the sends.
 *
 * All state is private. Callers give notes and strokes; vx_render() writes the mix. Not thread-safe: one caller
 * (the audio render) owns it. */
#pragma once
#include <stdint.h>

#define VX_SR 44100.0f
#define VX_BLOCK 32                       /* the most frames one vx_render() call takes */

enum { VX_AISLING = 4, VX_CHARACTERS, VX_LOOKS = 8 };     /* the models' own styles; the presets of an instrument */
/* The numbers are in the saves: none may move. VX_VOCAL is an empty place (the first singer's); it means VX_SWARA. */
enum { VX_VEENA, VX_VIOLIN, VX_FLUTE, VX_GUITAR, VX_NADASWARAM, VX_VOCAL, VX_MANDOLIN, VX_CHITRAVINA, VX_SAX,
       VX_KEYS, VX_VIOLA, VX_SLIDE, VX_JALA, VX_HARMONIUM, VX_FUSION, VX_SWARA, VX_ELECTRIC,
       VX_SWARA_WOMAN, VX_SWARA_GIRL, VX_SWARA_BOY, VX_SYNTH, VX_NLEAD };
static inline int vx_singer(int v) { return v==VX_SWARA || (v>=VX_SWARA_WOMAN && v<=VX_SWARA_BOY); }
static inline int vx_has_violin(int v) { return v == VX_FLUTE || v == VX_KEYS || vx_singer(v); }   /* a violinist accompanies */
enum { VX_PA, VX_SA1, VX_SA2, VX_SA_LOW, VX_NSTRING };   /* tanpura strings, in plucking order */
/* mridangam strokes. Right head (valanthalai, harmonic, tuned to tara Sa): nam (index on the rim, rings the upper
 * harmonics), dhin (open, the fundamental), chapu (little finger on the rim, the even harmonics ring), dheem (open
 * centre, long), ki and ta (damped). Left head (thoppi): tha (closed slap), thom (open bass), gumki (bass, its pitch
 * pressed up). Both: tham (thom + nam), dhom (thom + dheem). */
enum { VX_MR_NAM, VX_MR_DHIN, VX_MR_CHAPU, VX_MR_DHEEM, VX_MR_KI, VX_MR_TA, VX_MR_THA, VX_MR_THOM, VX_MR_GUMKI,
       VX_MR_THAM, VX_MR_DHOM, VX_MR_N };

/* the upa-pakkavadyam. GHATAM (a clay pot): nam (fingers near the neck: the shell rings), ki (fingertips, damped),
 * gumki (the palm on the mouth: the pot's air, its pitch sinking as the mouth closes on the belly), dhom (both).
 * KANJIRA (a frame drum, lizard skin, one pair of jingles): bass (open), bend (open, the left hand pressing the skin:
 * its pitch rises), nam (near the rim, ringing), ki (fingertips, damped). The jingles sound with every stroke. */
/* the periya melam (with the nadaswaram: vx_temple). TAVIL: the toppi, struck with a stick (bass, its pitch sinking
 * as the skin settles): tom (open), dhi (the stick left on the skin); the valandalai, the right hand in thimbles: din
 * (open, ringing), ta (a thimble's crack, damped), ki (fingertips, damped). TALAM: a pair of small bronze cymbals, open
 * (ringing) or closed (held together). */
enum { VX_GH_NAM = VX_MR_N, VX_GH_KI, VX_GH_GUMKI, VX_GH_DHOM, VX_KJ_BASS, VX_KJ_BEND, VX_KJ_NAM, VX_KJ_KI,
       VX_TV_TOM, VX_TV_DHI, VX_TV_DIN, VX_TV_TA, VX_TV_KI, VX_TL_OPEN, VX_TL_CLOSED, VX_ST_N };

void vx_init(void);
void vx_resonance(int index, float hz);
int vx_muted(void);
void vx_scene(int part, int preset, const float t[4]);
enum { VX_DRONE, VX_HALL, VX_PLAYERS, VX_FX };
void vx_sruti(float sa_hz);               /* madhya Sa in Hz (tanpura retunes on its next pluck) */
void vx_tanpura_pluck(int string, float vel);   /* string VX_PA..VX_SA_LOW, vel 0..1 */
/* the first string's pitch over madhya Sa, from its next pluck: 3/4 mandra Pa (the default), or the raga's mandra Ma
 * (2/3, 45/64) for a raga without Pa; anything outside 0.6..0.8 gives Pa */
void vx_tanpura_first(float ratio);
float vx_tanpura_hz(int string);          /* the pitch a string was last plucked at, Hz (0 before its first pluck) */
void vx_stroke(int stroke, float vel);   /* a stroke VX_MR_* .. VX_TL_* (others: silent), vel 0..1 */
/* the temple ensemble (periya melam), on with the nadaswaram: the ottu's drone instead of the tanpura (plucks are
 * ignored), the tavil instead of the mridangam (its strokes played on the tavil: the left head's on the toppi, the
 * right's on the valandalai), the ghatam's and the kanjira's on a second tavil, softer. */
void vx_temple(int on);
void vx_ottu(int on);                     /* the ottu (temple only): blown on madhya Sa's octave as the nadaswaram's Sa,
                                           * or let go */
/* the lead: one voice at a time. A note is articulated (pluck, bow, breath) by vx_lead_on and bent by vx_lead_pitch,
 * which the caller sends once a block (a gamaka contour): the pitch glides to it across the next vx_render call. Hz is
 * clamped to 50..1600 (NaN: kept as it was). */
void vx_lead(int voice);                  /* VX_VEENA.. (clamped); a change of voice silences the old one */
void vx_backing(int ch, const float t[4], int level); /* 0 mute, 50 original, 100 twice the gain */
void vx_tone(int voice, int ch, const float t[4]);   /* preset 0..7, four controls -1..1 (0: its own sound) */
void vx_lead_on(float hz, float vel);     /* vel 0..1 */
void vx_lead_pitch(float hz);
void vx_lead_joined(void);
void vx_swara_seek(int samples);
void vx_swara_length(int ms);
void vx_swara_next(int c);              /* the swara after this one (0: none), after vx_lead_on */
void vx_lead_roll(float pulse, float len);   /* the jalatharangam's next note: samples between the strokes that keep it alive, its length */
void vx_lead_syll(int c);   /* (v14) the singer's next syllable: 'S' 'R' 'G' 'M' 'P' 'D' 'N' its swara, else akaram */
/* a singer in an alapana: 0 aa, 'h' na, 'd' da, 't' ta, 'R' ri, for the next vx_lead_on; a note joined on the same
 * breath (0..1: how marked); the breath taken before the next phrase. Other voices: ignored. */
void vx_alapana_syll(int c);
/* a singer's tanam: 'a', 't' ta, 'n' na, 'N' nam, 'T' tam, 'O' tom, 'o' nom (those ending in m close to a hum);
 * stress 0..1: a push from just above the swara */
void vx_tanam_syll(int c, float stress);
void vx_alapana_join(float mark);
void vx_alapana_breath(void);
void vx_lead_off(void);                  /* let go (the veena: the palm damps the string, -60 dB in 0.4 s) */
void vx_lead_breath(float b);             /* the nadaswaram's and the flute's breath on a held note, 0.3..1 (softer is
                                           * darker and quieter; 30 ms); other voices: ignored */
void vx_acc_on(float hz, float vel);      /* the accompanist, vel 0..1: under the flute the violin (v8, a bow); under the
                                           * nadaswaram the second nadaswaram (the pair's other, v10); else nothing */
void vx_acc_pitch(float hz);
void vx_acc_off(void);
float vx_lead_hz(void);                  /* the lead's and the violin's pitch now, Hz (as last rendered) */
float vx_acc_hz(void);
void vx_levels(float tanpura, float mridangam, float lead, float reverb);   /* each 0..1 */
void vx_render(float *l, float *r, int n);      /* writes n (<= VX_BLOCK) frames, about -12 dBFS peak */
void vx_silence(void);                    /* every voice and the hall quiet, now */
float vx_string_level(int string);        /* a tanpura string's amplitude now, 0..1 (the screen) */
int vx_ok(void);                          /* 1: all float state finite, no denormals */
