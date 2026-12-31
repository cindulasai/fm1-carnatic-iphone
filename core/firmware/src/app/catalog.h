/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef FM1_CATALOG_H
#define FM1_CATALOG_H
#include "../dsp/raga.h"
#include "../dsp/voices.h"
/* Only the browser changes order: alphabetical by raga name. Flash and the composer keep stable IDs. */
static const uint8_t catalog[RAGA_N]={
    29,13,107,131,19,10,36,39,150,40,38,41,132,9,113,100,42,43,120,34,
    114,44,124,45,17,46,47,118,103,48,25,49,112,141,50,121,52,51,134,135,
    117,138,0,53,22,149,54,55,3,105,56,57,58,59,31,5,60,61,35,62,
    63,109,64,65,66,16,26,4,136,144,137,125,33,67,68,69,37,14,70,123,
    28,71,72,12,139,73,1,102,133,74,30,151,122,75,143,101,76,77,106,152,
    78,79,130,80,108,140,32,147,81,23,82,2,145,153,20,126,83,84,115,85,
    86,18,11,15,6,87,110,21,116,8,88,129,128,89,90,91,92,93,94,119,
    7,95,146,142,24,96,97,127,27,98,99,148,104,111,
};
static const struct { int first; const char *name; } families[]={
    {0,"A"}, {10,"B"}, {21,"C"}, {25,"D"}, {33,"G"}, {40,"H"}, {50,"J"}, {53,"K"}, {73,"L"}, {75,"M"}, {88,"N"}, {100,"P"}, {105,"R"}, {114,"S"}, {139,"T"}, {141,"V"}, {152,"Y"},
};

static int catalog_pos(int id)
{
    for (int i=0;i<RAGA_N;i++)
        if (catalog[i]==id) return i;
    return 0;
}

/* K4 walks the instruments alphabetically; VOCAL MALE stands for the man and the boy, VOCAL FEMALE for the woman
 * and the girl. */
static const int8_t voice_order[]={VX_SYNTH,VX_CHITRAVINA,VX_ELECTRIC,VX_FLUTE,VX_FUSION,VX_GUITAR,VX_HARMONIUM,VX_JALA,VX_KEYS,
    VX_MANDOLIN,VX_NADASWARAM,VX_SAX,VX_SLIDE,VX_VEENA,VX_VIOLA,VX_VIOLIN,
    VX_SWARA_WOMAN,VX_SWARA};
static inline int voice_pos(int v)
{
    if (v==VX_SWARA_BOY || v==VX_SWARA_GIRL) v=v==VX_SWARA_BOY?VX_SWARA:VX_SWARA_WOMAN;
    for (int i=0;i<(int)sizeof voice_order;i++) if (voice_order[i]==v) return i;
    return 0;
}
#endif
