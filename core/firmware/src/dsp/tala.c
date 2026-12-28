/* SPDX-License-Identifier: GPL-3.0-only */
/* Tala (tala.h). Sollu cells and phrases are original, written from the standard mridangam vocabulary. */
#include "tala.h"

static const tala_t TALAS[TALA_N] = {
    {"ADI", 8, 4, 3, {4, 2, 2}, {K_BEAT, K_FINGER, K_FINGER, K_FINGER, K_BEAT, K_WAVE, K_BEAT, K_WAVE}},
    {"RUPAKA", 6, 4, 2, {2, 4, 0}, {K_BEAT, K_WAVE, K_BEAT, K_FINGER, K_FINGER, K_FINGER}},
    {"MISRA CHAPU", 7, 2, 3, {3, 2, 2}, {K_WAVE, K_FINGER, K_FINGER, K_BEAT, K_FINGER, K_BEAT, K_FINGER}},
    {"KHANDA CHAPU", 5, 2, 2, {2, 3, 0}, {K_BEAT, K_FINGER, K_BEAT, K_FINGER, K_FINGER}},
    /* misra jati jhampa: a laghu of 7 (a clap, six fingers), an anudrutam (a clap), a drutam (a clap, a wave) */
    {"MISRA JHAMPA", 10, 4, 3, {7, 1, 2},
     {K_BEAT, K_FINGER, K_FINGER, K_FINGER, K_FINGER, K_FINGER, K_FINGER, K_BEAT, K_BEAT, K_WAVE}},
    /* khanda jati triputa: a laghu of 5, two drutams */
    {"KHANDA TRIPUTA", 9, 4, 3, {5, 2, 2}, {K_BEAT, K_FINGER, K_FINGER, K_FINGER, K_FINGER, K_BEAT, K_WAVE, K_BEAT, K_WAVE}},
    /* adi in 2 kalai: Adi's eight kriyas, each done twice (16 counts) */
    {"ADI 2 KALAI", 16, 4, 3, {8, 4, 4},
     {K_BEAT, K_BEAT, K_FINGER, K_FINGER, K_FINGER, K_FINGER, K_FINGER, K_FINGER, K_BEAT, K_BEAT, K_WAVE, K_WAVE, K_BEAT,
      K_BEAT, K_WAVE, K_WAVE}},
};

/* khanda jati ata: two laghus of 5, two drutams */
static const tala_t ATA = {"ATA", 14, 4, 4, {5, 5, 2, 2},
    {K_BEAT, K_FINGER, K_FINGER, K_FINGER, K_FINGER, K_BEAT, K_FINGER, K_FINGER, K_FINGER, K_FINGER, K_BEAT, K_WAVE, K_BEAT, K_WAVE}};

static const char *const SOLLU[VX_ST_N] = {"Nam", "Dhin", "Chapu", "Dheem", "Ki", "Ta", "Tha", "Thom", "Gumki",
                                           "Tham", "Dhom", "Nam", "Ki", "Gumki", "Dhom", "Thom", "Gumki", "Nam", "Ki",
                                           "Tom", "Dhi", "Din", "Ta", "Ki", "Ching", "Chap"};
/* nam dhin chapu dheem ki ta tha thom gumki tham dhom, on the ghatam and on the kanjira */
static const uint8_t ON[2][VX_MR_N] = {
    {VX_GH_NAM, VX_GH_NAM, VX_GH_NAM, VX_GH_GUMKI, VX_GH_KI, VX_GH_KI, VX_GH_KI, VX_GH_GUMKI, VX_GH_GUMKI, VX_GH_DHOM,
     VX_GH_DHOM},
    {VX_KJ_NAM, VX_KJ_NAM, VX_KJ_NAM, VX_KJ_BASS, VX_KJ_KI, VX_KJ_KI, VX_KJ_KI, VX_KJ_BASS, VX_KJ_BEND, VX_KJ_BEND,
     VX_KJ_BASS},
};

int tala_on(int p, int s) { return (p == TL_GHATAM || p == TL_KANJIRA) && s >= 0 && s < VX_MR_N ? ON[p - 1][s] : s; }

int tala_player(int s)
{
    return s < 0 || s >= VX_ST_N ? -1 : s < VX_MR_N ? TL_MRIDANGAM : s < VX_KJ_BASS ? TL_GHATAM
         : s < VX_TV_TOM ? TL_KANJIRA : s < VX_TL_OPEN ? TL_TAVIL : TL_TALAM;
}

const tala_t *tala_get(int t) { return t == TALA_ATA ? &ATA : &TALAS[t < 0 ? 0 : t >= TALA_N ? TALA_N - 1 : t]; }
int tala_cycle_ticks(const tala_t *t) { return t->aksharas * TALA_TPA; }
int tala_matra_ticks(const tala_t *t) { return TALA_TPA / t->gati; }
const char *tala_sollu(int s) { return s >= 0 && s < VX_ST_N ? SOLLU[s] : "-"; }

int tala_is_bass(int s)
{
    return s == VX_MR_THOM || s == VX_MR_GUMKI || s == VX_MR_THAM || s == VX_MR_DHOM || s == VX_MR_DHEEM ||
           s == VX_GH_GUMKI || s == VX_GH_DHOM || s == VX_KJ_BASS || s == VX_KJ_BEND || s == VX_TV_TOM;
}

/* one character a matra: N nam, D dhin, C chapu, M dheem, k ki, t ta, h tha (left), o thom, g gumki, A tham,
 * O dhom, . rest */
static int code(char c)
{
    switch (c) {
    case 'N': return VX_MR_NAM;
    case 'D': return VX_MR_DHIN;
    case 'C': return VX_MR_CHAPU;
    case 'M': return VX_MR_DHEEM;
    case 'k': return VX_MR_KI;
    case 't': return VX_MR_TA;
    case 'h': return VX_MR_THA;
    case 'o': return VX_MR_THOM;
    case 'g': return VX_MR_GUMKI;
    case 'A': return VX_MR_THAM;
    case 'O': return VX_MR_DHOM;
    default: return -1;
    }
}

static uint32_t mix(uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h;
}

/* cells, one an akshara: [gati 4 | 2][role][density][variant]. Roles: 0 samam, 1 an anga's start, 2 inside,
 * 3 the last akshara (back to samam). Each samam cell opens on a bass stroke. */
static const char *const CELL4[4][3][3] = {
    {{"O...", "O...", "O..."}, {"O.N.", "O.kN", "A.N."}, {"O.kN", "OkNk", "A.kN"}},
    {{"o...", "N...", "A..."}, {"o.N.", "A.N.", "C.N."}, {"o.kN", "AkNk", "CkNk"}},
    {{"N...", "....", "D..."}, {"N.D.", "D.N.", "NkD."}, {"NkDk", "DkNk", "tkNk"}},
    {{"N...", "D...", "N..."}, {"N.kN", "D.kN", "NkN."}, {"tkNk", "kNkN", "NkNk"}},
};
static const char *const CELL2[4][3][3] = {
    {{"O.", "O.", "O."}, {"O.", "Ok", "A."}, {"Ok", "Ok", "Ak"}},
    {{"o.", "N.", "A."}, {"o.", "N.", "C."}, {"oN", "Nk", "Ck"}},
    {{"..", "N.", ".."}, {"N.", "D.", "k."}, {"Nk", "Dk", "tk"}},
    {{"N.", "D.", "N."}, {"Nk", "D.", "kN"}, {"kN", "tk", "Nk"}},
};

static int emit(stroke_t *out, int n, int max, int tick, int stroke, int vel)
{
    if (stroke < 0 || n >= max)
        return n;
    out[n].tick = (uint16_t)tick;
    out[n].stroke = (uint8_t)stroke;
    out[n].vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
    return n + 1;
}

int tala_theka(const tala_t *t, uint32_t cycle, int density, uint32_t seed, stroke_t *out, int max)
{
    int a, m, n = 0, mt = tala_matra_ticks(t), anga = 0, in_anga = 0;
    if (density < 0)
        density = 0;
    if (density > 3)
        density = 3;
    if (density == 3) {                                /* a faran: every matra, bass on samam and each anga */
        static const char RUN[] = "tkNkDkNk";
        for (a = 0; a < t->aksharas; a++) {
            int role = a == 0 ? 0 : in_anga == 0 ? 1 : 2;
            for (m = 0; m < t->gati; m++)
                n = emit(out, n, max, a * TALA_TPA + m * mt, m == 0 && role == 0 ? VX_MR_DHOM
                         : m == 0 && role == 1 ? VX_MR_THOM : code(RUN[(a * t->gati + m + (int)(seed % 2u)) % 8]),
                         m == 0 ? (role <= 1 ? 112 : 96) : 78 + (int)(mix(seed, (uint32_t)(a * 8 + m) ^ cycle) % 12u));
            if (++in_anga >= t->anga[anga]) {
                in_anga = 0;
                if (anga < t->nangas - 1)
                    anga++;
            }
        }
        return n;
    }
    for (a = 0; a < t->aksharas; a++) {
        int role = a == 0 ? 0 : a == t->aksharas - 1 ? 3 : in_anga == 0 ? 1 : 2;
        uint32_t v = mix(seed ^ cycle * 0x51u, (uint32_t)a) % 3u;
        const char *cell = t->gati == 4 ? CELL4[role][density][v] : CELL2[role][density][v];
        for (m = 0; m < t->gati; m++) {
            int vel = m == 0 ? (role <= 1 ? 112 : 92) : 70 + (int)(mix(seed, (uint32_t)(a * 8 + m) ^ cycle) % 16u);
            n = emit(out, n, max, a * TALA_TPA + m * mt, code(cell[m]), vel);
        }
        if (++in_anga >= t->anga[anga]) {
            in_anga = 0;
            if (anga < t->nangas - 1)
                anga++;
        }
    }
    return n;
}

/* tisra: three matras an akshara; [role][density][variant] as CELL4 */
static const char *const CELL3[4][3][3] = {
    {{"O..", "O..", "A.."}, {"O.k", "O.N", "A.k"}, {"OkN", "ONk", "AkN"}},
    {{"o..", "N..", "A.."}, {"o.N", "N.k", "A.N"}, {"oNk", "NkD", "AkN"}},
    {{"N..", "D..", "N.."}, {"N.k", "D.N", "NkD"}, {"tkN", "DkN", "NkD"}},
    {{"N..", "D..", "N.."}, {"NkN", "D.k", "N.N"}, {"tkN", "kNk", "NkN"}},
};

int tala_tisra(const tala_t *t, uint32_t cycle, int density, uint32_t seed, stroke_t *out, int max)
{
    int a, m, n = 0, anga = 0, in_anga = 0;
    density = density < 0 ? 0 : density > 2 ? 2 : density;
    for (a = 0; a < t->aksharas; a++) {
        int role = a == 0 ? 0 : a == t->aksharas - 1 ? 3 : in_anga == 0 ? 1 : 2;
        const char *cell = CELL3[role][density][mix(seed ^ cycle * 0x51u ^ 0x3Bu, (uint32_t)a) % 3u];
        for (m = 0; m < 3; m++)
            n = emit(out, n, max, a * TALA_TPA + m * (TALA_TPA / 3), code(cell[m]),
                     m == 0 ? (role <= 1 ? 112 : 92) : 70 + (int)(mix(seed, (uint32_t)(a * 8 + m) ^ cycle) % 16u));
        if (++in_anga >= t->anga[anga]) {
            in_anga = 0;
            if (anga < t->nangas - 1)
                anga++;
        }
    }
    return n;
}

int tala_turn(const tala_t *t, int k, int *start, int *len, int *player)
{
    int a = t->aksharas * t->gati, q = t->gati == 4 ? a / 4 : t->gati, st, l;
    if (k < 0)
        return 0;
    if (k < 3)
        st = k * a, l = a;
    else if (k < 7)
        st = 3 * a + (k - 3) * (a / 2), l = a / 2;
    else if (k < 7 + a / q)
        st = 5 * a + (k - 7) * q, l = q;
    else
        return 0;
    *start = st;
    *len = l;
    *player = k % 3;
    return 1;
}

int tala_koraippu(const tala_t *t, int who, uint32_t seed, int cycle, stroke_t *out, int max)
{
    stroke_t ph[64];
    int k, st, len, p, n = 0, mt = tala_matra_ticks(t), C = tala_cycle_ticks(t), players[TL_NPLAYER], np = 0;
    for (p = 0; p < TL_NPLAYER; p++)
        if (who >> p & 1)
            players[np++] = p;
    if (!np || cycle < 0 || cycle >= TALA_KORAIPPU)
        return 0;
    for (k = 0; tala_turn(t, k, &st, &len, &p); k++) {
        int at = st * mt - cycle * C, m, i;                 /* the turn's start from this cycle's samam */
        p = players[k % np];
        if (at + len * mt <= 0 || at >= C)
            continue;
        m = tala_theka(t, k < 3 ? 0u : k < 7 ? 1u : 2u, 2, seed ^ 0x6B0Fu, ph, 64);   /* the step's phrase */
        for (i = 0; i < m && ph[i].tick < len * mt; i++)
            if (at + ph[i].tick >= 0 && at + ph[i].tick < C)
                n = emit(out, n, max, at + ph[i].tick, tala_on(p, ph[i].stroke), ph[i].vel);
    }
    return n;
}

/* korvai phrases, one character a matra, each ending on its landing stroke (thom) */
static const char *const PHRASE[] = {"kNo", "NkNo", "NkDNo", "N.kDNo", "N.D.kNo", "N.kNDkNo", "N.D.kNkNo"};
#define NPHRASE 7

static int len(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

int tala_korvai(const tala_t *t, int cycles, uint32_t seed, stroke_t *out, int max, int *phrase, int *gap)
{
    static const char FILL[] = "NkDkNkDk";            /* the run-up inside each phrase: tha ka dhi ki .. */
    int total, cyc, mt = tala_matra_ticks(t), n = 0, p, g, f, start, i, r, k, pi;
    const char *ph;
    if (cycles < 1)
        cycles = 1;
    if (cycles > 4)
        cycles = 4;
    cyc = t->aksharas * t->gati;                       /* matras a cycle */
    total = cycles * cyc;                              /* matras to the landing samam */
    pi = (int)(mix(seed, 1u) % NPHRASE);
    g = (int)(mix(seed, 2u) % 4u);
    if (3 * len(PHRASE[pi]) + 2 * g > total + 1) {     /* (a short cycle: the shortest phrase, no gap) */
        pi = 0;
        g = 0;
    }
    ph = PHRASE[pi];
    /* three phrases and two gaps end on matra `total`: each phrase grows by f filler matras until the run-in before
     * the first is under a cycle */
    f = total + 1 - (3 * len(ph) + 2 * g) - (cyc - 1);
    f = f > 0 ? (f + 2) / 3 : 0;
    p = f + len(ph);
    start = total + 1 - (3 * p + 2 * g);
    for (i = 0; i < start; i++)                        /* the run-in: a quiet ki-ta under the cycle */
        n = emit(out, n, max, i * mt, i % 2 ? VX_MR_KI : VX_MR_TA, 64);
    for (r = 0; r < 3; r++) {
        int at = start + r * (p + g);
        for (k = 0; k < p; k++) {
            int c = k < f ? code(FILL[k % 8]) : code(ph[k - f]);
            n = emit(out, n, max, (at + k) * mt, c, (k == 0 ? 100 : 84) + 9 * r);
        }
    }
    if (phrase)
        *phrase = p;
    if (gap)
        *gap = g;
    return n;
}

/* one segment of the mohara: `pat` from matra `at` (one character a matra, '.' a rest) */
static int seg(stroke_t *out, int n, int max, int mt, int at, const char *pat, int len, int vel)
{
    int k;
    for (k = 0; k < len && pat[k]; k++)
        n = emit(out, n, max, (at + k) * mt, code(pat[k]), k == 0 ? vel : vel - 16);
    return n;
}

int tala_mohara(const tala_t *t, uint32_t seed, stroke_t *out, int max)
{
    static const char *const A8[2] = {"D.kNo.kN", "N.kDo.N."}, *const A4[2] = {"DkNo", "NkDo"},
                      *const A3[2] = {"Dko", "Nko"}, *const A1[2] = {"D", "N"},
                      *const A12[2] = {"D.kNo.kNDkNo", "N.kDo.N.NkDo"},          /* (v9: Adi's phrase, then Rupaka's) */
                      *const A10[2] = {"D.kNo.DkNo", "N.kDo.NkDo"},
                      *const A24[2] = {"D.kNo.kND.kNo.kNDkNoDkNo", "N.kDo.N.N.kDo.N.NkDoNkDo"};
    int g = t->gati, a = t->aksharas * g, x = (a - 4 * g) / 2, mt = tala_matra_ticks(t), n = 0, at = 0, c, v;
    const char *A, *B = "tkNktkNk", *C = g == 4 ? "A..N.o.." : "A.No", *one = "A", *D = g == 4 ? "NkDo..NkDo..NkDo"
                                                                                                     : "Do.Do.Do";
    v = (int)(mix(seed, 3u) % 2u);
    A = x == 8 ? A8[v] : x == 4 ? A4[v] : x == 3 ? A3[v] : x == 12 ? A12[v] : x == 10 ? A10[v] : x == 24 ? A24[v]
                                                                                              : A1[v];
    /* (Adi 8, Rupaka 4, Misra 3, Khanda 1; Misra Jhampa 12, Khanda Triputa 10, Adi 2-kalai 24 matras) */
    for (c = 0; c < 3; c++) {                          /* A B A C, A B A C, A B A 1 */
        n = seg(out, n, max, mt, at, A, x, 100);
        n = seg(out, n, max, mt, at += x, B, 2 * g, 76);
        n = seg(out, n, max, mt, at += 2 * g, A, x, 100);
        at += x;
        if (c < 2)
            n = seg(out, n, max, mt, at, C, 2 * g, 112), at += 2 * g;
        else
            n = seg(out, n, max, mt, at, one, g, 112), at += g;
    }
    n = seg(out, n, max, mt, at, A, x, 100);           /* A 1 */
    n = seg(out, n, max, mt, at += x, one, g, 112);
    n = seg(out, n, max, mt, at += g, A, x, 100);      /* A D */
    return seg(out, n, max, mt, at + x, D, 4 * g, 112);
}

int tala_upa(const tala_t *t, const stroke_t *mr, int n, int temple, int morsing, int density, uint32_t cycle,
             uint32_t seed, stroke_t *out, int max)
{
    int i, j, k = 0, a = 0;
    uint8_t start[TALA_MAXA] = {0};
    density = density < 0 ? 0 : density > 2 ? 2 : density;
    for (j = 0; j < t->nangas; j++) {               /* each anga's first akshara */
        start[a] = 1;
        a += t->anga[j];
    }
    for (i = 0; i < n; i++) {
        int tick = mr[i].tick, ak = tick / TALA_TPA, on = tick % TALA_TPA == 0, vel = mr[i].vel * 2 / 5;
        int r = (int)(mix(seed ^ 0xA5u, (uint32_t)tick ^ cycle * 0x9Du) % 100u);
        if (ak >= t->aksharas)
            continue;
        if (temple ? (on ? start[ak] && (ak == 0 || r < 60 + 15 * density) : r < 6 + 8 * density)
                   : on || r < 35 + 15 * density)
            k = emit(out, k, max, tick, tala_on(TL_GHATAM, mr[i].stroke), temple ? vel : mr[i].vel * 11 / 20);
        if (morsing) {                                /* (its rests are where the ghatam plays) */
            if (on ? start[ak] || r >= 18 : r >= 91)
                k = emit(out, k, max, tick, tala_on(TL_KANJIRA, mr[i].stroke), mr[i].vel * 4 / 5);
        } else if (on ? ak == t->aksharas - 1
                      : r >= (temple ? 88 : 41) - 10 * density || (ak == t->aksharas - 1 && r < 30 + 20 * density))
            k = emit(out, k, max, tick, tala_on(TL_KANJIRA, mr[i].stroke), temple ? vel : mr[i].vel * 3 / 5);
    }
    return k;
}
