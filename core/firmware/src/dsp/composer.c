/* SPDX-License-Identifier: GPL-3.0-only */
/* Composer (composer.h). */
#include "composer.h"
#include "voices.h"
#include "repertoire.h"

#define PH_MAX 48                         /* notes a phrase, at most */
#define PULSE (TALA_TPA / 2)              /* tanam's pulse: half an akshara */

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

static uint32_t rnd(comp_t *c)
{
    c->rng ^= c->rng << 13;
    c->rng ^= c->rng >> 17;
    c->rng ^= c->rng << 5;
    return c->rng;
}
static int rint_(comp_t *c, int lo, int hi) { return lo + (int)(rnd(c) % (uint32_t)(hi - lo + 1)); }   /* lo..hi */
static int chance(comp_t *c, int pct) { return (int)(rnd(c) % 100u) < pct; }
static uint32_t vrnd(comp_t *c)            /* the violin's stream (the lead's untouched by it) */
{
    c->vrng ^= c->vrng << 13;
    c->vrng ^= c->vrng >> 17;
    c->vrng ^= c->vrng << 5;
    return c->vrng;
}

int comp_ticks(int kalam, int ms)
{
    int t = (ms * clampi(kalam, 40, 120) + 2500) / 5000;
    return t < 1 ? 1 : t;
}

/* ------------------------------------------------------------------ the raga's ladder --- */
static const raga_t *G(const comp_t *c) { return raga_get(c->cfg.raga); }
static int V(const comp_t *c) { return raga_vakra(G(c)); }
static int lowest(const raga_t *g);
static int highest(const raga_t *g);   /* a vakra raga: moves only as its scales do (raga.h) */

/* the vakra raga's moves from L inside lo..hi, into out; the count */
static int vmoves(const comp_t *c, int L, int lo, int hi, int8_t *out)
{
    int8_t mv[RAGA_NMOVES];
    int n = raga_moves(G(c), L, mv), k, m = 0;
    for (k = 0; k < n; k++)
        if (mv[k] >= lo && mv[k] <= hi)
            out[m++] = mv[k];
    return m;
}

/* m swaras from x to A along the vakra raga's moves (raga_can: the caller makes sure exactly m - 1 moves can lead
 * there): mostly on in one direction, the nearer move more often, never a b a b while another way remains */
/* a depth-first search for the rest of a vakra path from out[j - 1]: in range, no a b a b, each move one from which
 * the rest can still reach A; tries the moves in the running direction first (now and then the other), shuffled */
static int8_t vtail[2];                       /* what follows a path being searched (a korvai's first two), else */
static int vntail;                            /* none: kept from a b a b across the join too */

#define VD_MAX 160                            /* (the longest walk searched: a kalpanaswaram round, <= 137) */

static int vdone(const int8_t *out, int m, int A)   /* the walk's end: on A, no a b a b into what follows */
{
    int8_t t[5];
    int n = 0, k;
    for (k = m - 3 < 0 ? 0 : m - 3;
         k < m; k++)
        t[n++] = out[k];
    for (k = 0; k < vntail; k++)
        t[n++] = vtail[k];
    for (k = 3; k < n; k++)
        if (t[k] == t[k - 2] && t[k - 1] == t[k - 3])
            return 0;
    return out[m - 1] == A;
}

static int8_t vd_cand[VD_MAX][RAGA_NMOVES] SCORE_POOL;   /* the search's moves at each depth: static, not on the stack */
static uint8_t vd_n[VD_MAX], vd_k[VD_MAX];    /* (the audio interrupt's stack is small: no recursion) */

static void vd_moves(comp_t *c, const raga_reach_t *R, const int8_t *out, int j, int m, int lo, int hi, int dir)
{
    const raga_t *g = G(c);
    int8_t mv[RAGA_NMOVES], *cand = vd_cand[j];
    int nm, nc = 0, k, x = out[j - 1];
    nm = raga_moves(g, x, mv);
    if (chance(c, 25))
        dir = -dir;
    for (k = 0; k < nm; k++)
        if (mv[k] >= lo && mv[k] <= hi && raga_can(g, R, mv[k], m - 1 - j) &&
            !(j >= 3 && out[j - 3] == out[j - 1] && out[j - 2] == mv[k]))
            cand[nc++] = mv[k];
    for (k = nc - 1; k > 0; k--) {                /* shuffled, the running direction first */
        int q = rint_(c, 0, k);
        int8_t tmp = cand[k];
        cand[k] = cand[q];
        cand[q] = tmp;
    }
    for (k = 1; k < nc; k++) {
        int q = k;
        while (q > 0 && (cand[q] - x) * dir > 0 && (cand[q - 1] - x) * dir < 0) {
            int8_t tmp = cand[q];
            cand[q] = cand[q - 1];
            cand[q - 1] = tmp;
            q--;
        }
    }
    vd_n[j] = (uint8_t)nc;
    vd_k[j] = 0;
}

/* the rest of the walk out[j0..m-1] from out[j0 - 1] onto A, depth first (moves tried as vd_moves orders them);
 * each node entered spends one of *budget; 1: found */
static int vdfs(comp_t *c, const raga_reach_t *R, int8_t *out, int j0, int m, int A, int lo, int hi, int dir,
                int *budget)
{
    int j = j0;                                   /* (j0 < m: every caller has a swara still to walk) */
    if (m > VD_MAX || --*budget < 0)
        return 0;
    vd_moves(c, R, out, j0, m, lo, hi, dir);
    for (;;) {
        if (vd_k[j] < vd_n[j]) {
            int8_t y = vd_cand[j][vd_k[j]++];
            out[j] = y;
            if (j + 1 >= m) {
                if (vdone(out, m, A))
                    return 1;
            } else if (--*budget >= 0) {
                vd_moves(c, R, out, j + 1, m, lo, hi, y > out[j - 1] ? 1 : -1);
                j++;
            }
        } else if (j == j0)
            return 0;
        else
            j--;
    }
}

static void vpath(comp_t *c, int8_t *out, int m, int x, int A, int lo, int hi)
{
    const raga_t *g = G(c);
    raga_reach_t R;
    int j, dir = A >= x ? 1 : -1, budget = 4000;
    raga_reach(g, A, &R);
    out[0] = (int8_t)x;
    if (m < 2 || vdfs(c, &R, out, 1, m, A, lo, hi, dir, &budget))
        return;

    for (j = 1; j < m; j++) {
        int8_t mv[RAGA_NMOVES], cand[RAGA_NMOVES];
        int r = m - 1 - j, nm = raga_moves(g, x, mv), pass, k, nc = 0, y = RAGA_NONE;
        if (chance(c, 25))
            dir = -dir;
        for (pass = 0; pass < 4 && !nc; pass++)   /* (cornered: first the direction gives way, the trill rule, the range) */
            for (k = 0; k < nm; k++) {
                int t = mv[k];
                if (!raga_can(g, &R, t, r) || (pass < 3 && (t < lo || t > hi)))
                    continue;
                if (pass < 2 && j >= 3 && out[j - 3] == out[j - 1] && out[j - 2] == t)
                    continue;
                if (pass == 0 && (t - x) * dir < 0)
                    continue;
                cand[nc++] = (int8_t)t;
            }
        if (nc) {
            y = cand[rint_(c, 0, nc - 1)];
            if (chance(c, 60))                    /* (the nearer move, more often) */
                for (k = 0; k < nc; k++)
                    if ((cand[k] > x ? cand[k] - x : x - cand[k]) < (y > x ? y - x : x - y))
                        y = cand[k];
        } else {                                  /* (no way there: callers never ask it; the move nearest A) */
            y = nm ? mv[0] : A;
            for (k = 1; k < nm; k++)
                if ((mv[k] - A) * (mv[k] - A) < (y - A) * (y - A))
                    y = mv[k];
        }
        dir = y > x ? 1 : -1;
        out[j] = (int8_t)y;
        x = y;
    }
    out[m - 1] = (int8_t)A;                       /* (the landing, as callers need it) */
}

static int climbable(const raga_t *g, int L)   /* a note some lower note moves up to (vakra: Begada's Ni is not) */
{
    int a;
    for (a = L - 1; a >= RAGA_LMIN(g); a--)
        if (raga_ok(g, a, L))
            return 1;
    return 0;
}

static int vdist(const raga_t *g, const raga_reach_t *R, int from)   /* fewest moves to R's target (RAGA_RMAX + 1: none) */
{
    int k;
    for (k = 0; k <= RAGA_RMAX && !raga_can(g, R, from, k); k++)
        ;
    return k;
}

static int lowest(const raga_t *g)        /* the lowest position at or above mandra Pa (-500 cents) */
{
    int L = RAGA_LMIN(g);
    while (raga_cents(g, L) < -500.0f)
        L++;
    /* A mandra Pa with no way in or out inside the concert register
     * cannot serve as a link in a swara round. */
    switch (g-raga_get(0)) {
    case 20: case 38: return -2;             /* Sahana, Bageshri */
    case 23: case 35: case 36: case 152: return -1;    /* Reethigowla, Kanada, Andolika; Neelambari ("no movement below mandra nishada": SSP) */
    case 58: case 62: case 69: case 84: return -2;
    case 77: return 0; /* Navarasa Kanada needs lower Ma to return from mandra Pa */
    case 31: return -2;                      /* Kalyanavasantham */
    default: return L;
    }
}
static int highest(const raga_t *g)       /* the highest position at or below tara Pa (1902 cents) */
{
    int L = RAGA_LMAX(g);
    while (raga_cents(g, L) > 1902.0f)
        L--;
    /* The upper Pa needs a still higher swara to enter or leave it. */
    switch (g-raga_get(0)) {
    case 31: case 36: case 69: case 77: case 84: case 130: case 131: case 136: return L-1;
    default: return L;
    }
}
static int at_cents(const raga_t *g, float cents)   /* the lowest position at or above `cents` */
{
    int L = lowest(g);
    while (L < highest(g) && raga_cents(g, L) < cents)
        L++;
    return L;
}
static int nyasa_below(const raga_t *g, int L)       /* the nearest nyasa at or below L (Sa always is one) */
{
    while (!raga_is_nyasa(g, L))
        L--;
    if (raga_cents(g, L) < -500.0f)                     /* (never below mandra Pa: the nearest above instead) */
        while (!raga_is_nyasa(g, ++L))
            ;
    return L;
}

/* ------------------------------------------------------------------ phrases --- */
typedef struct {
    int n;
    int8_t L[PH_MAX];
    int ms[PH_MAX];                       /* alapana: each note's length; tanam: pulses */
    uint8_t accent[PH_MAX];
    uint8_t anya[PH_MAX];                 /* raga_anya's marks */
    uint8_t janta[PH_MAX];                /* the second of a janta pair */
} phrase_t;

static void add(phrase_t *p, int L)
{
    if (p->n < PH_MAX - 1) {              /* (the last slot is kept for the phrase's nyasa) */
        p->L[p->n] = (int8_t)L;
        p->accent[p->n] = 0;
        p->anya[p->n] = 0;
        p->n++;
    }
}

/* walk from the last note to `to`, mostly by steps, now and then a skip or a turn (up two, back one) */
static void vwalk(comp_t *c, phrase_t *p, int to);

static void walk(comp_t *c, phrase_t *p, int to)
{
    int cur = p->L[p->n - 1];
    if (V(c)) {
        vwalk(c, p, to);
        return;
    }
    while (cur != to) {                           /* (every pass brings cur closer: it ends) */
        int dir = to > cur ? 1 : -1, gap = (to - cur) * dir;
        if (gap >= 3 && chance(c, 12)) {          /* a turn: two ahead, one back */
            add(p, cur + 2 * dir);
            add(p, cur + dir);
            cur += dir;
            continue;
        }
        cur += (gap >= 2 && chance(c, 15)) ? 2 * dir : dir;
        add(p, cur);
    }
    if (p->L[p->n - 1] != to) {           /* (out of room: land where the phrase must) */
        p->L[p->n] = (int8_t)to;
        p->accent[p->n] = 0;
        p->anya[p->n] = 0;
        p->n++;
    }
}

/* the vakra raga's walk: the fewest moves to `to`, now and then a turn aside (a move that keeps the distance) */
/* The unrestricted shortest path can dip under mandra Pa or cross
 * tara Sa just to get back down to the next swara. Route the connector
 * inside the stage first, widening only when the raga needs a turn. */
static int route(const raga_t *g,int from,int to,int lo,int hi,phrase_t *p)
{
    int8_t queue[RAGA_NMOVES],prev[RAGA_NMOVES],mv[RAGA_NMOVES];
    int head=0,tail=1;
    if (from<lo || from>hi || to<lo || to>hi) return 0;
    queue[0]=from;
    uint32_t seen=1u<<(from-lo);
    while (head<tail) {
        int l=queue[head++];
        if (l==to) {
            if (!p) return 1;
            int count=0;
            while (l!=from) {
                queue[count++]=l;
                l=prev[l-lo];
            }
            while (count) add(p,queue[--count]);
            return 1;
        }
        int n=raga_moves(g,l,mv);
        for (int j=0;j<n;j++) {
            int x=mv[j];
            if (x<lo || x>hi || (seen>>(x-lo)&1u)) continue;
            seen|=1u<<(x-lo);
            prev[x-lo]=l;
            queue[tail++]=x;
        }
    }
    return 0;
}

static void vwalk(comp_t *c, phrase_t *p, int to)
{
    const raga_t *g = G(c);
    raga_reach_t R;
    int cur = p->L[p->n - 1], turns = 0;
    int lo=lowest(g),hi=c->plan[c->sec].hi;
    if (c->plan[c->sec].part==PT_MAKARINI) {
        if (hi==g->n && cur<hi) --hi;
        if (c->sec==c->nsec-1) lo=0;
    }
    raga_reach(g, to, &R);
    while (cur != to) {
        int8_t mv[RAGA_NMOVES], cand[RAGA_NMOVES];
        int nm = raga_moves(g, cur, mv), d = vdist(g, &R, cur), k, nc = 0, aside;
        if (d > RAGA_RMAX)
            break;
        aside = turns < 2 && p->n + d + 2 < PH_MAX - 1 && chance(c, 15);
        for (k = 0; k < nm; k++)
            if (vdist(g, &R, mv[k]) == d - 1 || (aside && vdist(g, &R, mv[k]) == d))
                cand[nc++] = mv[k];
        cur = cand[rint_(c, 0, nc - 1)];
        if (cur<lo || cur>hi) {
            int from=p->L[p->n-1];
            if (route(g,from,to,lo,hi,p) || route(g,from,to,lowest(g),highest(g),p)) return;
        }
        turns += vdist(g, &R, cur) == d;
        if (p->n >= PH_MAX - 1)
            break;
        add(p, cur);
    }
}

#ifndef FX_JIVA
#define FX_JIVA 25
#endif
#ifndef FX_KR
#define FX_KR 4500
#endif
#ifndef FX_BRK
#define FX_BRK 40
#endif
/* alapana note lengths: passing notes short; jiva notes dwelt on; the peak and the closing nyasa held */
static void alapana_times(comp_t *c, phrase_t *p, int peak_i, float speed, int final)
{
    const raga_t *g = G(c);
    int i;
    for (i = 0; i < p->n; i++) {
        int L = p->L[i], ms = c->temple ? rint_(c, 120, 230) : rint_(c, 170, 300);   /* (the nadaswaram: florid) */
        if (speed >= 1.0f && raga_is_jiva(g, L) && chance(c, c->temple ? 20 : c->fluid ? FX_JIVA : 50))   /* (brisk passages do not linger;
                                                   * the nadaswaram's long notes 6-8 a minute, measured) */
            ms += rint_(c, 250, 700);
        if (i == peak_i && speed >= 1.0f)
            ms = (raga_is_jiva(g, L) || raga_is_nyasa(g, L)) && (!(c->temple || c->fluid) || chance(c, 40)) ? rint_(c, 600, 1400)
                                                                                             : rint_(c, 300, 500);
        ms = (int)((float)ms * speed);
        if (i == p->n - 1)
            ms = final ? rint_(c, 2600, 4000) : c->temple || c->fluid ? (chance(c, 50) ? rint_(c, 350, 550) : rint_(c, 800, 1500))
                                                       : rint_(c, 1100, 2200);
        p->ms[i] = ms;
    }
    if (c->temple && speed >= 1.0f && peak_i + 2 < p->n - 1 && chance(c, 80))
        for (i = peak_i + 1; i < p->n - 1; i++)   /* the nadaswaram: a bhriga down from the peak, lightning fast
                                                   * (Rajaratnam Pillai: docs/V11_NADASWARAM_IDIOM.md) */
            p->ms[i] = rint_(c, 65, 110);
    if (c->temple || c->fluid) {                  /* the karvais spaced, 3 s or more apart (the masters: 6-8 a minute);
                                                   * the closing nyasa always held */
        uint32_t at = c->now;
        for (i = 0; i < p->n; i++) {
            if (p->ms[i] >= 600) {
                if (c->kr_at != 0xFFFFFFFFu && at - c->kr_at < (uint32_t)comp_ticks(c->cfg.kalam, c->temple ? 3000 : FX_KR) &&
                    !(final && i == p->n - 1))
                    p->ms[i] = rint_(c, 350, 550);
                else
                    c->kr_at = at;
            }
            at += (uint32_t)comp_ticks(c->cfg.kalam, p->ms[i]);
        }
    }
}

static void push(comp_t *c, const comp_ev_t *e)
{
    if (c->qn < COMP_Q) {
        c->q[(c->qh + c->qn) % COMP_Q] = *e;
        c->qn++;
        if (c->qn > c->qmax)
            c->qmax = c->qn;
    }
    if (c->acc && e->kind == EV_NOTE && !e->acc &&
        (e->part == PT_THEME || e->part == PT_SANGATI || (e->part == PT_KORVAI && !c->form) || e->part == PT_CLOSE)) {   /* (a concert's large korvai: the
                                                   * lead and the drums; the violin too would pass the CPU budget) */
        comp_ev_t v = *e;                         /* the violin along with the lead in the song and its korvais,
                                                   * 50 ms behind (the player's delay) [docs/VIOLIN_RESEARCH.md] */
        v.acc = 1;
        push(c, &v);
    }
}

/* queue a phrase as notes from now; gap: silence after it, ms (alapana) or pulses (tanam) */
static void emit(comp_t *c, const phrase_t *p, int part, int pulsed, int gap)
{
    int i;
    for (i = 0; i < p->n; i++) {
        comp_ev_t e = {0};
        int d = pulsed ? p->ms[i] * PULSE : comp_ticks(c->cfg.kalam, p->ms[i]);
        e.at = c->now;
        e.dur = (uint16_t)clampi(d, 1, 60000);
        if ((c->temple || c->fluid) && !pulsed && i + 1 < p->n && p->ms[i] >= 150 &&   /* (unpulsed: the alapana's parts) */
            (((p->L[i + 1] == p->L[i] || (i && p->L[i - 1] < p->L[i] && p->L[i + 1] < p->L[i])) && chance(c, 85)) ||
             (c->fluid && chance(c, FX_BRK))))
            e.dur = (uint16_t)clampi(d - comp_ticks(c->cfg.kalam, rint_(c, 100, 180)), 1, 60000);   /* the reed tongued
                                                   * shut: a break before a repeated swara, at the summit's turn */
        e.kind = EV_NOTE;
        e.stage = (uint8_t)c->stage;
        e.part = (uint8_t)part;
        e.section = (uint8_t)c->sec;
        e.L = p->L[i];
        e.prev = (int8_t)(i ? p->L[i - 1] : RAGA_NONE);
        e.next = (int8_t)(i + 1 < p->n ? p->L[i + 1] : RAGA_NONE);
        e.vel = pulsed ? (uint8_t)(p->accent[i] ? 112 : 84)
                       : (uint8_t)(74 + 30 * (i < p->n - 1 - i ? i : p->n - 1 - i) / (p->n / 2 + 1));   /* swells to the middle */
        e.depth = (uint8_t)c->cfg.gamaka;
        e.accent = p->accent[i];
        e.end = (uint8_t)(i == p->n - 1);
        e.piece = c->piece;
        e.anya = p->anya[i];
        e.janta = p->janta[i];
        e.acc = c->vturn;
        push(c, &e);
        c->now += (uint32_t)clampi(d, 1, 60000);
    }
    c->now += pulsed ? (uint32_t)(gap * PULSE) : (uint32_t)comp_ticks(c->cfg.kalam, gap);
}

static void plan(comp_t *c, int part, int nph, int lo, int hi)
{
    if (c->nsec < COMP_PLAN) {
        c->plan[c->nsec].part = (uint8_t)part;
        c->plan[c->nsec].nph = (uint8_t)nph;
        c->plan[c->nsec].lo = (int8_t)lo;
        c->plan[c->nsec].hi = (int8_t)hi;
        c->nsec++;
    }
}

/* ------------------------------------------------------------------ alapana --- */
static void plan_alapana(comp_t *c)
{
    int main_ = c->form == CF_MAIN, more = main_ ? 11 : c->form ? 3 : 0;   /* (a concert: phrases for its ideas to grow in) */
    const raga_t *g = G(c);
    static const float TARGET[4] = {280.0f, 480.0f, 680.0f, 930.0f};   /* each vardhani stage's frontier: Ga, Ma, Pa, Dha/Ni */
    int k, n = g->n, lo = lowest(g), top = highest(g);
    c->nsec = 0;
    c->anya_n = 0;
    plan(c, PT_AKSHIPTIKA, (uint8_t)rint_(c, 2, 3), (int8_t)lo, (int8_t)n);
    for (k = 0; k < 4; k++) {
        int hi = at_cents(g, TARGET[k]);
        while (V(c) && !climbable(g, hi))        /* (vakra: a frontier reached from below; Begada's Ni is not) */
            hi--;
        /* A vakra ascent can reach a note without being able to
         * return yet. Include the smallest necessary turn in the plan. */
        if (V(c)) {
            int target=hi;
            for (int l=lo;l<=target;l++)
                while (hi<n && (!route(g,0,l,lo,hi,0) || !route(g,l,0,lo,hi,0))) ++hi;
        }
        plan(c, PT_VARDHANI, rint_(c, 2, 3) + more, lo, hi);    /* (phrases start near where the last one rested) */
    }
    plan(c, PT_STHAYI, (uint8_t)(rint_(c, 2, 3) + more - more / 3), (int8_t)(n - 2), (int8_t)clampi(at_cents(g, 1430.0f), n, top));
    if (c->temple) {                              /* the nadaswaram dwells above: on to tara Pa */
        int hi = clampi(at_cents(g, 1900.0f), n, top);
        while (V(c) && !climbable(g, hi))
            hi--;
        plan(c, PT_STHAYI, (uint8_t)rint_(c, 2, 3), (int8_t)(n - 1), (int8_t)hi);
    }
    plan(c, PT_MAKARINI, 2 + main_, (int8_t)lo, (int8_t)n);
    plan(c, PT_MAKARINI, 1, 0, (int8_t)(n / 2 + 1));
}

static int prayoga_phrase(comp_t *c, phrase_t *p, int lo, int hi)
{
    const raga_t *g = G(c);
    int8_t ph[RAGA_MAXPH];
    int tries, m = 0, i, j;
    for (tries = 0; tries < 8 && !m; tries++) {
        m = raga_prayoga(g, rint_(c, 0, RAGA_NPRAY - 1), ph, RAGA_MAXPH);
        for (i = 0; i < m; i++)
            if (ph[i] < lo || ph[i] > hi)
                m = 0;
    }
    if (m && p->n) {                              /* (inside a phrase: walk to its first note, then join it) */
        walk(c, p, ph[0]);
        for (j = 1; j < m; j++)
            add(p, ph[j]);
    } else
        for (j = 0; j < m; j++)
            add(p, ph[j]);
    return m;
}

static int has_anya(const raga_t *g)
{
    int8_t a[RAGA_MAXPH];
    uint8_t b[RAGA_MAXPH];
    return raga_anya(g, 0, a, b, RAGA_MAXPH) > 0;
}

/* an anya swara's phrase (raga_anya), in an octave inside lo..hi, whole (a phrase cut short is none); 0 when none
 * fits (p untouched, or plain notes where room ran out). The swara it displaces may sound
 * near it, as in "pa sa ni3 SA ni2 da pa" [S9] */
static int anya_phrase(comp_t *c, phrase_t *p, int lo, int hi)
{
    const raga_t *g = G(c);
    int8_t ph[RAGA_MAXPH];
    uint8_t mk[RAGA_MAXPH];
    int i0 = rint_(c, 0, RAGA_NANYA - 1), m = 0, k, j, q, o = 0, ok = 0;
    for (j = 0; j < RAGA_NANYA && !ok; j++) {     /* (from a phrase drawn, the next that fits) */
        m = raga_anya(g, (i0 + j) % RAGA_NANYA, ph, mk, RAGA_MAXPH);
        for (q = 0; m && q < 3 && !ok; q++) {    /* (the octave: madhya first, then tara, then mandra) */
            o = q == 0 ? 0 : q == 1 ? g->n : -g->n;
            ok = 1;
            for (k = 0; k < m; k++)
                ok &= ph[k] + o >= lo && ph[k] + o <= hi && ph[k] + o >= RAGA_LMIN(g) && ph[k] + o <= RAGA_LMAX(g);
        }
    }
    if (!ok)
        return 0;
    walk(c, p, ph[0] + o);                        /* (p holds the phrase's start: never empty) */
    for (k = 1; k < m; k++)
        add(p, ph[k] + o);
    for (k = 0, ok = p->n >= m; k < m && ok; k++)   /* (out of room after all: plain notes, no anya) */
        ok = p->L[p->n - m + k] == ph[k] + o;
    if (!ok)
        return 0;
    for (k = 0; k < m; k++)
        p->anya[p->n - m + k] = mk[k];
    c->anya_n++;
    return 1;
}


#define ANYA_PCT 12                       /* each phrase from the Pa frontier on: about half the alapanas carry one */
/* janta (Abhogi): the phrase's last descent sung with its inner swaras doubled, "ma ga ga ri ri sa" [C3]; each pair
 * shares the note's time, the second struck again (raga_gamaka: janta) */
static void janta(phrase_t *p)
{
    phrase_t q = {0};
    int k = p->n - 1, i;
    while (k > 0 && p->L[k - 1] > p->L[k])
        k--;
    if (p->n - k < 3 || p->n + (p->n - k - 2) > PH_MAX)
        return;
    for (i = 0; i < p->n; i++) {
        q.L[q.n] = p->L[i], q.ms[q.n] = p->ms[i], q.accent[q.n] = p->accent[i], q.anya[q.n] = p->anya[i], q.n++;
        if (i > k && i < p->n - 1) {              /* an inner swara of the descent: twice */
            q.ms[q.n - 1] = p->ms[i] / 2;
            q.L[q.n] = p->L[i], q.ms[q.n] = p->ms[i] - p->ms[i] / 2, q.janta[q.n] = 1, q.n++;
        }
    }
    *p = q;
}

/* the violin's echo of the lead's alapana phrase: all of it or its tail, 1.00..1.65 s behind (the player adds its
 * 50 ms: 1.05..1.70 s, the measured per-artist medians), in about 70 % of phrases; never over its last echo
 * [docs/VIOLIN_RESEARCH.md] */
static void echo(comp_t *c, const phrase_t *p, int part, uint32_t t0)
{
    int i, s, lag;
    uint32_t at = t0, end;
    if ((int)(vrnd(c) % 100u) >= 72)
        return;
    s = (vrnd(c) & 1u) || p->n <= 3 ? 0 : (int)(vrnd(c) % (uint32_t)(p->n - 3)) + 1;   /* (a tail of >= 3) */
    lag = comp_ticks(c->cfg.kalam, 1000 + (int)(vrnd(c) % 651u));
    for (i = 0; i < s; i++)
        at += (uint32_t)clampi(comp_ticks(c->cfg.kalam, p->ms[i]), 1, 60000);
    if (at + (uint32_t)lag < c->ech_end || c->en + p->n - s > COMP_ECH)
        return;                                   /* (over the last echo: none) */
    at += (uint32_t)lag;
    for (i = s; i < p->n; i++) {
        comp_ev_t e = {0};
        int d = clampi(comp_ticks(c->cfg.kalam, p->ms[i]), 1, 60000);
        e.at = at;
        e.dur = (uint16_t)d;
        e.kind = EV_NOTE;
        e.stage = (uint8_t)c->stage;
        e.part = (uint8_t)part;
        e.section = (uint8_t)c->sec;
        e.L = p->L[i];
        e.prev = (int8_t)(i > s ? p->L[i - 1] : RAGA_NONE);
        e.next = (int8_t)(i + 1 < p->n ? p->L[i + 1] : RAGA_NONE);
        e.vel = 84;
        e.depth = (uint8_t)c->cfg.gamaka;
        e.end = (uint8_t)(i == p->n - 1);
        e.piece = c->piece;
        e.anya = p->anya[i];
        e.janta = p->janta[i];
        e.acc = 2;                                /* (an echo: 2) */
        c->ech[c->en++] = e;
        if (c->en > c->emax)
            c->emax = c->en;
        at += (uint32_t)d;
    }
    end = at;
    c->ech_end = end;
}

/* ---- a concert's alapana: ideas that grow [docs/CONCERT.md]. Around each stage's resting place one idea (the raga's
 * prayoga, a turn of the player's line, or a short walk) is stated, then sung in new ways: reaching higher before its
 * own close, moved along the raga, built up from its first swaras, its close dwelt on, and in brikkas. It keeps its
 * lengths, so that it is known again. */
enum { MT_STATE, MT_REACH, MT_MOVE, MT_BUILD, MT_DWELL, MT_BRIKKA, MT_N };
static void swara_path(comp_t *c, int8_t *out, int m, int x, int A, int lo, int hi);
static int trill(const int8_t *L, int n);
static int vmoves_ok(const comp_t *c, const int8_t *L, int n);
static int line_turn(comp_t *c, int8_t *M, int lo, int hi);

static int fresh_idea(comp_t *c, const int8_t *M, int m, int strict)   /* not had yet (strict: nor its first four swaras) */
{
    uint32_t h = 0;
    int i;
    for (i = 0; i < m; i++)
        h = h << 5 | (uint32_t)(M[i] + 16);
    for (i = 0; i < c->nused && i < COMP_USED; i++) {
        uint32_t u = c->used[i], a = h, b = u;
        while (strict && a >> 20)
            a >>= 5;
        while (strict && b >> 20)
            b >>= 5;
        if (u == h || (strict && a == b))
            return 0;
    }
    c->used[c->nused++ % COMP_USED] = h;
    return 1;
}

static int motif(comp_t *c, int8_t *M, int lo, int hi)   /* a new idea in lo..hi: its swaras, 3..6; 0: none fits */
{
    const raga_t *g = G(c);
    int8_t ph[RAGA_MAXPH];
    int t, i, m, top;
    if (!c->vturn && chance(c, 60) && (m = line_turn(c, M, lo, hi)) && fresh_idea(c, M, m, 0))
        return m;
    for (t = 0; t < 40; t++) {
        if (t < 12 && chance(c, 60)) {
            m = raga_prayoga(g, rint_(c, 0, RAGA_NPRAY - 1), ph, RAGA_MAXPH);
            for (i = 0; i < m && ph[i] >= lo && ph[i] <= hi; i++)
                ;
            if (i < m || m < 3)
                continue;
            m = m > 6 ? 6 : m;
        } else {
            int x, A;
            m = rint_(c, 4, 6);
            A = nyasa_below(g, clampi(rint_(c, hi - 4, hi), lo, hi));
            x = clampi(A + rint_(c, -3, 3), lo, hi);
            if (A < lo || (V(c) && x == A))
                continue;
            swara_path(c, ph, m, x, A, lo, hi);
            for (i = 0; i < m && ph[i] >= lo && ph[i] <= hi; i++)
                ;
            if (i < m || (V(c) && !vmoves_ok(c, ph, m)))
                continue;
        }
        for (i = top = 0; i < m; i++)
            top |= ph[i] != ph[0];
        if (!top || trill(ph, m) || (t < 36 && !fresh_idea(c, ph, m, t < 24)))
            continue;
        for (i = 0; i < m; i++)
            M[i] = ph[i];
        return m;
    }
    return 0;
}

static void grow_phrase(comp_t *c, phrase_t *p, int way, int lo, int hi)
{
    const raga_t *g = G(c);
    const int8_t *M = c->mt;
    int n = c->mtn, i, j, k, e, mx = M[0], mn = M[0], at[8], len[8], from[8], na = 0;
#define PUT(a, b, by) do { if (na < 8 && p->n + (b) - (a) + 14 < PH_MAX) { \
        if (p->n) walk(c, p, M[a] + (by)); else add(p, M[a] + (by)); \
        at[na] = p->n - 1, from[na] = (a), len[na++] = (b) - (a); \
        for (j = (a) + 1; j < (b); j++) add(p, M[j] + (by)); } } while (0)
    for (i = 1; i < n; i++)
        mx = M[i] > mx ? M[i] : mx, mn = M[i] < mn ? M[i] : mn;
    if (way == MT_STATE && (c->last - M[0] > 2 || M[0] - c->last > 2) && c->last >= lo && c->last <= hi)
        add(p, c->last);                          /* (far off: from where the last phrase rested) */
    if (way == MT_MOVE) {
        int8_t w[8];
        int by = mx + 2 <= hi && chance(c, 65) ? 1 : -1, done = 0;
        PUT(0, n, 0);
        for (k = 1; k <= 3; k++) {
            for (i = 0; i < n; i++)
                w[i] = (int8_t)(M[i] + by * k);
            if (mx + by * k > hi || mn + by * k < lowest(g) || (V(c) && !vmoves_ok(c, w, n)))
                break;                            /* (vakra: only where the raga itself moves so) */
            PUT(0, n, by * k);
            done++;
        }
        if (!done)
            way = MT_REACH, p->n = na = 0;
    }
    if (way == MT_REACH) {                        /* (internal scalar expansion: Widdess, in Field 2018) */
        int top = clampi(mx + rint_(c, 1, 2), lo, highest(g));
        while (V(c) && top > mx && !(climbable(g, top) && route(g, M[n - 2], top, lo, highest(g), 0) && route(g, top, M[n - 1], lo, highest(g), 0)))
            top--;
        PUT(0, n - 1, 0);
        walk(c, p, top);
        walk(c, p, M[n - 1]);
    } else if (way == MT_BUILD) {                 /* (srotovaha: the stream widens) */
        for (k = n > 4 ? n - 2 : 2; k <= n; k++)
            PUT(0, k, 0);
    } else if (way == MT_DWELL) {
        PUT(0, n, 0);
        PUT(n - 2, n, 0);
        PUT(0, n, 0);
    } else if (way == MT_BRIKKA) {
        PUT(0, n, 0);
        PUT(0, n, 0);
        k = hi;
        while (V(c) && k > mx && !(climbable(g, k) && route(g, M[n - 1], k, lowest(g), hi, 0)))
            k--;
        walk(c, p, k);
    } else if (way == MT_STATE)
        PUT(0, n, 0);
#undef PUT
    e = nyasa_below(g, clampi(p->L[p->n - 1], lo, hi));
    if (V(c) && e < lo)
        e = 0;
    walk(c, p, e);
    for (i = k = 0; i < p->n; i++)
        if (p->L[i] > p->L[k])
            k = i;
    alapana_times(c, p, k, way == MT_BRIKKA ? 0.5f : 1.0f, 0);
    if (way == MT_STATE && na)                    /* its lengths: kept as first sung */
        for (i = 0; i < n; i++)
            c->mt_ms[i] = at[0] + i < p->n - 1 ? p->ms[at[0] + i] : 420;
    else if (way != MT_BRIKKA)
        for (k = 0; k < na; k++)
            for (i = 0; i < len[k]; i++)
                if (at[k] + i < p->n - 1)
                    p->ms[at[k] + i] = c->mt_ms[from[k] + i] * (na > 2 ? 3 : 4) / 4;
}

static int grow(comp_t *c, phrase_t *p, int part, int lo, int hi, int last_of_sec)   /* 0: the phrase is another kind */
{
    int way, i;
    if (!c->form || (part != PT_VARDHANI && part != PT_STHAYI) || last_of_sec || !c->phrase)
        return 0;
    if (c->phrase == 1 || !c->mtn || c->mt_n >= 4) {   /* (four ways an idea, then the next) */
        if (part == PT_STHAYI && c->nidea && c->phrase == 1) {   /* the alapana's first idea, an octave up */
            int n = G(c)->n;
            for (i = 0; i < c->nidea && c->idea[i] + n >= lo && c->idea[i] + n <= hi; i++)
                c->mt[i] = (int8_t)(c->idea[i] + n);
            c->mtn = i == c->nidea ? i : motif(c, c->mt, lo, hi);
        } else
            c->mtn = motif(c, c->mt, lo, hi);
        if (!c->mtn)
            return 0;
        c->mt_ways = c->mt_n = 0;
        if (!c->nidea && !c->vturn)
            for (c->nidea = c->mtn, i = 0; i < c->mtn; i++)
                c->idea[i] = c->mt[i];
        way = MT_STATE;
    } else
        do
            way = rint_(c, MT_REACH, MT_N - 1);
        while (c->mt_ways >> way & 1);
    c->mt_ways |= 1 << way;
    c->mt_n++;
    grow_phrase(c, p, way, lo, hi);
    return 1;
}

/* a b a b a, where a signature phrase meets the walk after it (Mukhari's R M P M P, then M): where, or -1 */
static int wavers(const phrase_t *p)
{
    int i;
    for (i = 0; i + 4 < p->n; i++)
        if (p->L[i] != p->L[i + 1] && p->L[i] == p->L[i + 2] && p->L[i] == p->L[i + 4] && p->L[i + 1] == p->L[i + 3])
            return i;
    return -1;
}

static void once(phrase_t *p)                     /* one a b is enough */
{
    int i;
    while ((i = wavers(p)) >= 0)
        for (p->n -= 2, i += 2; i < p->n; i++)
            p->L[i] = p->L[i + 2], p->accent[i] = p->accent[i + 2], p->anya[i] = p->anya[i + 2];
}

static void alapana_phrase(comp_t *c)
{
    const raga_t *g = G(c);
    phrase_t p = {0};
    int part = c->plan[c->sec].part, lo = c->plan[c->sec].lo, hi = c->plan[c->sec].hi, n = g->n;
    int last_of_sec = c->phrase == c->plan[c->sec].nph - 1, frontier = c->phrase == 0, end, peak, i, peak_i = 0;
    float speed = 1.0f;
    if (grow(c, &p, part, lo, hi, last_of_sec))
        goto sung;
    if (part == PT_AKSHIPTIKA) {
        int gr = raga_graha(g);
        if (c->sec == 0 && c->phrase == 0 && gr >= 0 && chance(c, 50))
            add(&p, gr);                          /* the graha: Madhyamavati's alapana opens on Ma (madhyama graha) */
        else if (!prayoga_phrase(c, &p, lo, hi))
            add(&p, 0);
        end = last_of_sec ? 0 : nyasa_below(g, p.L[p.n - 1]);
        walk(c, &p, end);
        for (i = 0; i < 8 && wavers(&p) >= 0; i++) {   /* (the opening's prayoga stays whole: another one) */
            p.n = 0;
            if (!prayoga_phrase(c, &p, lo, hi))
                add(&p, 0);
            end = last_of_sec ? 0 : nyasa_below(g, p.L[p.n - 1]);
            walk(c, &p, end);
        }
    } else if (part == PT_MAKARINI) {
        speed = 0.55f;                            /* brikka: brisk */
        int opening=c->sec == c->nsec - 1 ? rint_(c, 2, hi) : hi;
        if (V(c) && c->sec==c->nsec-1)
            while (opening>0 && !route(g,opening,0,0,hi,0)) --opening;
        add(&p,opening);
        if (c->sec != c->nsec - 1) {              /* a sweep down the range, a turn, then down to rest */
            walk(c, &p, clampi(rint_(c, -2, -1), lo, hi));   /* (into mandra: the sweep spans the range) */
            int turn = rint_(c, 2, n - 1);
            while (V(c) && turn>0 && (!route(g,0,turn,lo,n-1,0) || !route(g,turn,0,lo,n-1,0)))   /* (vakra: a turn the sweep can rise to) */
                turn--;
            walk(c, &p, turn);
        }
        walk(c, &p, 0);
    } else {
        int start = clampi(c->last + rint_(c, -2, 1), lo, hi);
        peak = frontier ? hi : clampi(hi - rint_(c, 0, 2), start, hi);
        if (part == PT_STHAYI)
            end = last_of_sec ? n : nyasa_below(g, clampi(rint_(c, n - 1, hi), lo, hi));
        else if (last_of_sec)
            end = 0;
        else
            end = nyasa_below(g, clampi(rint_(c, hi - 3, hi), lo, hi));
        if (V(c) && end<lo) end=0;
        if (peak < end)                           /* (a phrase rises at least to the nyasa it rests on) */
            peak = end;
        if (start > peak)
            start = peak;
        add(&p, start);
        if (part == PT_VARDHANI && c->sec == 1 && c->phrase == 1 && lo < 0)   /* the mandra visit */
            walk(c, &p, rint_(c, lo, -1));
        if (!frontier && !last_of_sec && c->sec >= 3 && c->anya_n < 2 && has_anya(g) && chance(c, ANYA_PCT) &&
            anya_phrase(c, &p, lowest(g), hi)) {
            /* an anya swara's phrase, late in the alapana and sparing [docs/GAMAKA_RESEARCH.md] (up to the section's
             * frontier; below, any note of the stage: phrases fall to nyasas under the section) */
        } else if (!frontier && chance(c, 35) && prayoga_phrase(c, &p, lo, peak)) {
            /* a signature phrase inside the stage */
        }
        for (i = 0; i < p.n && p.L[i] < peak; i++)
            ;
        if (i == p.n)                             /* (a signature phrase that touched the peak already: no bounce) */
            walk(c, &p, peak);
        walk(c, &p, end);                         /* (a nyasa below the section's range: the phrase goes down to it) */
    }
    once(&p);
    for (i = 0; i < p.n; i++)
        if (p.L[i] > p.L[peak_i])
            peak_i = i;
    alapana_times(c, &p, peak_i, speed, part == PT_MAKARINI && c->sec == c->nsec - 1);
    if (raga_janta(g) && !(part == PT_AKSHIPTIKA && c->phrase == 0 && c->sec == 0) && chance(c, 40))
        janta(&p);                                /* (not the opening: its prayoga heard as it is) */
sung:
    c->last = p.L[p.n - 1];
    {
        uint32_t t0 = c->now;
        emit(c, &p, part, 0, rint_(c, 350, 900));
        if (c->acc && !c->temple && !c->vturn && !(c->sec == c->nsec - 1 && last_of_sec))
            echo(c, &p, part, t0);                /* (not the last: the violin's own alapana follows it) */
    }
}

/* ------------------------------------------------------------------ tanam --- */
static void plan_tanam(comp_t *c)
{
    const raga_t *g = G(c);
    static const float TARGET[5] = {480.0f, 680.0f, 980.0f, 1180.0f, 1430.0f};
    int k, n = g->n, top = highest(g);
    c->nsec = 0;
    for (k = 0; k < 5; k++)
        {
            int hi = clampi(at_cents(g, TARGET[k]), 2, top);
            while (V(c) && !climbable(g, hi))
                hi--;
            plan(c, PT_TANAM, (rint_(c, 2, 3) + (c->form ? 2 : 0)) * (c->sung ? 2 : 1), clampi(hi - n, lowest(g), hi), hi);   /* an octave below the frontier */
        }
    plan(c, PT_TANAM, 1, 0, (int8_t)n);
}

/* tanam motifs: directed shapes (runs, runs with a turn, descents, interleaved steps), one row a group size,
 * offsets in ladder steps; each is then sequenced up or down the raga */
static const int8_t SHAPE[4][5][7] = {
    {{0, 1, 2}, {0, 2, 1}, {2, 1, 0}, {0, -1, 1}, {1, 0, 2}},
    {{0, 1, 2, 3}, {0, 1, 2, 1}, {3, 2, 1, 0}, {0, 2, 1, 3}, {1, 0, 1, 2}},
    {{0, 1, 2, 3, 4}, {0, 1, 2, 3, 2}, {4, 3, 2, 1, 0}, {0, 2, 1, 3, 2}, {2, 1, 0, 1, 2}},
    {{0, 1, 2, 3, 4, 3, 2}, {0, 1, 2, 1, 2, 3, 4}, {4, 3, 2, 1, 0, 1, 2}, {0, 2, 1, 3, 2, 4, 3}, {0, 1, 2, 3, 2, 1, 0}},
};

/* a b a b in the phrase's last three notes and seg[0..k-1] (the vakra raga's joins) */
static int joins_trill(const phrase_t *p, const int8_t *seg, int k)
{
    int8_t t[3 + 16];
    int n = 0, i;
    for (i = p->n - 3 < 0 ? 0 : p->n - 3;
         i < p->n; i++)
        t[n++] = p->L[i];
    for (i = 0; i < k && n < 19; i++)
        t[n++] = seg[i];
    for (i = 3; i < n; i++)
        if (t[i] == t[i - 2] && t[i - 1] == t[i - 3])
            return 1;
    return 0;
}

/* the vakra raga's tanam: groups of the size, each from a note of the scale's run up (or down) to the next one's
 * first note in exactly the group's moves, so the groups climb (or fall) as the arohana (avarohana) does; then the
 * karvai, a nyasa (Sa at the close) the last group comes down to. Returns 0 when it could not keep from a b a b
 * (the caller tries again: `attempt` > 0 moves the run's start and the karvai) */
static int vtanam(comp_t *c, phrase_t *p, int gsize, int reps, int dir, int lo, int hi, int last_sec, int attempt)
{
    const raga_t *g = G(c);
    int8_t sc[2 * RAGA_MAXN + 4], run[5 * (RAGA_MAXN + 1)], seg[8], cl[64];
    int ns = raga_scale(g, dir < 0, sc, 2 * RAGA_MAXN + 4), nr = 0, o, i, r, first, w, k, ncl, q, tries, done, all = 1;
    raga_reach_t R;
    for (o = dir > 0 ? -2 : 1; dir > 0 ? o <= 1 : o >= -2; o += dir)   /* the scale's run across the octaves */
        for (i = 0; i < ns; i++) {
            int L = sc[i] + o * g->n;
            if (L >= lo && L <= hi && (!nr || (L - run[nr - 1]) * dir > 0))
                run[nr++] = (int8_t)L;
        }
    if (nr < 2)                                   /* (a range too narrow for a run: its ends) */
        run[0] = (int8_t)(dir > 0 ? lo : hi), run[1] = (int8_t)(dir > 0 ? hi : lo), nr = 2;
    if (last_sec)                                 /* the close: down to near Sa */
        for (first = 0; first < nr - 1 && run[first + reps < nr ?
                                                 first + reps : nr - 1] > 1; first++)
            ;
    else {                                        /* rising, the last group reaches the frontier; falling, from it */
        int span = nr - 1 - reps > 0 ?
                   nr - 1 - reps : 0;
        first = dir > 0 ? span - (span && chance(c, 30)) : (span && chance(c, 30));
    }
    if (attempt)
        first = clampi(first + rint_(c, -1, 1), 0, nr - 1);
    {                                             /* plan from the karvai back: each group's first note
                                                   * a run note (or the nearest) exactly gsize moves before the next */
        int8_t way[8];
        int K = last_sec ? 0 : run[first + reps - 1 < nr ?
                                   first + reps - 1 : nr - 1] - 1, best;
        while (!last_sec && K > lo && !raga_is_nyasa(g, K))   /* the karvai: a nyasa under the last group */
            K--;
        while (!last_sec && !raga_is_nyasa(g, K))
            K++;
        if (attempt > 1 && !last_sec) {           /* (another try: another nyasa in range) */
            int t = rint_(c, lo, hi);
            while (t > lo && !raga_is_nyasa(g, t))
                t--;
            K = raga_is_nyasa(g, t) ? t : K;
        }
        way[reps] = (int8_t)K;
        ncl = 0;                                  /* the last group comes down to the karvai: from these */
        for (q = K + 1; q <= highest(g); q++)
            if (raga_ok(g, q, K))
                cl[ncl++] = (int8_t)q;
        for (r = reps - 1; r >= 0; r--) {
            int want = run[first + r < nr ?
                           first + r : nr - 1], t, y, keep;
            best = RAGA_NONE;
            for (keep = 1; keep >= 0 && best == RAGA_NONE; keep--)   /* (the groups' firsts climb, or fall, in turn:
                                                                       * else the nearest that can) */
                for (y = 0; y < (r == reps - 1 ? ncl : 1); y++) {
                    raga_reach(g, r == reps - 1 ? cl[y] : way[r + 1], &R);
                    for (t = lo; t <= hi; t++)
                        if (raga_can(g, &R, t, r == reps - 1 ? gsize - 1 : gsize) &&
                            (!keep || r == reps - 1 || (way[r + 1] - t) * dir > 0) &&
                            (best == RAGA_NONE || (t - want) * (t - want) < (best - want) * (best - want)))
                            best = t;
                }
            way[r] = (int8_t)(best == RAGA_NONE ? want : best);   /* (some note is always that many moves before) */
        }
        for (r = 0; r < reps; r++) {
            for (tries = 0, done = 0; tries < 24 && !done; tries++) {
                int l2 = tries >= 12 ? lowest(g) : lo, h2 = tries >= 12 ? highest(g) : hi;   /* (cornered: wider) */
                if (r + 1 < reps)
                    vpath(c, seg, gsize + 1, way[r], way[r + 1], l2, h2);
                else {                            /* to a note above the karvai, then down onto it */
                    int8_t ok[RAGA_NMOVES];
                    int no = 0;
                    raga_reach_t R2;
                    for (q = 0; q < ncl; q++) {
                        raga_reach(g, cl[q], &R2);
                        if (raga_can(g, &R2, way[r], gsize - 1))
                            ok[no++] = cl[q];
                    }
                    if (!no)
                        break;
                    vpath(c, seg, gsize, way[r], ok[rint_(c, 0, no - 1)], l2, h2);
                    seg[gsize] = way[reps];
                }
                done = !joins_trill(p, seg, gsize + 1);
                /* vpath may widen its search to finish a group. Retry
                 * the motif if that would exceed the concert register. */
                for (int j=0;done && j<=gsize;j++) {
                    float cents=raga_cents(g,seg[j]);
                    if (cents < -500 || cents > 1902) done=0;
                }
            }
            if (!done)
                all = 0;
            for (k = 0; k < gsize; k++) {
                add(p, seg[k]);
                p->ms[p->n - 1] = 1;
                p->accent[p->n - 1] = (uint8_t)(k == 0);
            }
        }
        w = way[reps];
        (void)o;
    }
    p->L[p->n] = (int8_t)w;                       /* the karvai */
    p->ms[p->n] = last_sec ? 8 : rint_(c, 3, 4);
    p->accent[p->n] = 1;
    p->n++;
    return all;
}

/* the last resort: groups cut from the arohana (rising) or avarohana (falling) as sung, octave after octave (no
 * a b a b in them), the karvai a nyasa the last swara comes down to; the run nearest the range */
static int vtanam_scale(comp_t *c, phrase_t *p, int gsize, int reps, int dir, int lo, int hi, int last_sec)
{
    const raga_t *g = G(c);
    int8_t sc[2 * RAGA_MAXN + 4], seq[6 * (2 * RAGA_MAXN + 4)];
    int ns = raga_scale(g, dir < 0, sc, 2 * RAGA_MAXN + 4), n = 0, o, i, k, len = gsize * reps, best = -1, bk = 0, bd = 0;
    for (o = dir > 0 ? -3 : 2; dir > 0 ? o <= 2 : o >= -3; o += dir)
        for (i = n ? 1 : 0; i < ns; i++)          /* (each octave's Sa once) */
            seq[n++] = (int8_t)(sc[i] + o * g->n);
    for (i = 0; i + len < n; i++) {
        int out = 0, last = seq[i + len - 1], K = RAGA_NONE, d;
        for (k = 0; k < len; k++)
            out |= seq[i + k] < lowest(g) || seq[i + k] > highest(g);
        for (k = last - 1; k >= lowest(g) && K == RAGA_NONE; k--)
            if ((last_sec ? k == 0 : raga_is_nyasa(g, k)) && raga_ok(g, last, k))
                K = k;
        if (out || K == RAGA_NONE)
            continue;
        d = (dir > 0 ? last - hi : seq[i] - hi);
        d = last_sec ? K * K : d * d + (seq[i] < lo ? (lo - seq[i]) * (lo - seq[i]) : 0);
        if (best < 0 || d < bd)
            best = i, bk = K, bd = d;
    }
    if (best < 0)                                 /* (no run that long in the range: Saveri's arohana, five swaras an
                                                   * octave; the caller asks for a shorter one) */
        return 0;
    for (k = 0; k < len; k++) {
        add(p, seq[best + k]);
        p->ms[p->n - 1] = 1;
        p->accent[p->n - 1] = (uint8_t)(k % gsize == 0);
    }
    p->L[p->n] = (int8_t)bk;
    p->ms[p->n] = last_sec ? 8 : rint_(c, 3, 4);
    p->accent[p->n] = 1;
    p->n++;
    return 1;
}

/* ---- a singer's tanam [docs/TANAM.md]: the same swaras, in the short and long syllables vocalists use.
 * A cell sets a group: each note its place in the group, its pulses, its syllable (vx_tanam_syll; '-' carried on the
 * last one) and '!' a stress. A place given twice is the swara sung again (janta). After the tanams of Chembai,
 * Ariyakudi, Nedunuri, Ramnad Krishnan and M. L. Vasanthakumari in K. Devarajan, Music Academy Journal 89 (2018). */
static const char *const CELL[4][4] = {
    {"01t 12N!21t ", "01o 01t!11- 22t ", "01t 01t!11- 21n ", "03a 11N!21t "},
    {"01N!11t 21N!31t 32t ", "02t!11- 21N!31t ", "01t!11- 21t 31- 31N!31t ", "01t 11- 21N!32t "},
    {"01N!11t 21N!31t 41- 43t!", "03t!11o 21O!31t 41- ", "01N!01t 11- 21t 31- 41n ", "02t!11- 21N!31t 41- "},
    {"01a!11- 21n 31- 41N!51t 61- ", "01t!11- 21- 31o 41t!51- 61- ", "02t!11N!21t 31t!41- 51- 61- ", "01N!11t 21N!31t 42t!51- 61- "},
};
#define TN_PULSE (TALA_TPA / 4)           /* a singer's: four to an akshara, so the kalam sets it: 214 ms at 70, 150 at 100 */
typedef struct { comp_t *c; int vel, prev, held; comp_ev_t e; } tn_t;

/* one note out, once its next is known (L RAGA_NONE: the phrase's end) */
static void tn_note(tn_t *t, int L, int pulses, int syll, int stress)
{
    comp_t *c = t->c;
    if (t->held) {
        t->e.next = (int8_t)L;
        t->e.end = L == RAGA_NONE;
        push(c, &t->e);
        t->prev = t->e.L;
    }
    if (!(t->held = L != RAGA_NONE))
        return;
    t->e = (comp_ev_t){0};
    t->e.at = c->now;
    t->e.dur = (uint16_t)(pulses * TN_PULSE);
    t->e.kind = EV_NOTE;
    t->e.stage = (uint8_t)c->stage;
    t->e.part = PT_TANAM;
    t->e.section = (uint8_t)c->sec;
    t->e.L = (int8_t)L;
    t->e.prev = (int8_t)t->prev;
    t->e.vel = (uint8_t)clampi(t->vel + (stress ? 20 : pulses > 2 ? 10 : 0), 1, 127);
    t->e.depth = (uint8_t)c->cfg.gamaka;
    t->e.stroke = (uint8_t)syll;
    t->e.accent = (uint8_t)stress;
    t->e.janta = t->prev == L;
    t->e.piece = c->piece;
    c->now += t->e.dur;
}

static void sing_tanam(comp_t *c, const phrase_t *p, int close)
{
    tn_t t = {c, rint_(c, 74, 82), RAGA_NONE, 0, {0}};   /* a phrase a little stronger or softer */
    int i = 0, n = p->n - 1, K = p->L[p->n - 1], pick = rint_(c, 0, 3), turn = chance(c, 45) ? rint_(c, 0, 3) : pick;
    int akara = !close && chance(c, 18), group = 0;
    if (!c->phrase || chance(c, 45))              /* a long swara to begin: tom, tam or an open aa */
        tn_note(&t, p->L[0], 4, "OTa"[rint_(c, 0, 2)], 1);
    while (i < n) {
        int g = 1, last, k;
        while (i + g < n && !p->accent[i + g])
            g++;
        last = i + g >= n;
        if (!(akara && !last) && (g <= 5 ? g >= 3 : g == 7)) {
            for (const char *s = CELL[g == 7 ? 3 : g - 3][group & 1 ? turn : pick]; *s; s += 4)
                tn_note(&t, p->L[i + s[0] - '0'], s[1] - '0', s[2], s[3] == '!');
        } else                                    /* a run on aa, the jaw marking each swara */
            for (k = 0; k < g; k++)
                tn_note(&t, p->L[i + k], 1, k ? '-' : group ? 'a' : 't', !k);
        i += g;
        group++;
    }
    if (close) {                                  /* a-nam-ta nam-tom-ta nom ta */
        static const char END[] = "2a 2N!1t 1N 1O!1t 3o 8T!";
        for (const char *s = END; *s; s += 3)
            tn_note(&t, K, s[0] - '0', s[1], s[2] == '!');
    } else {                                      /* the resting swara: nam-ta, or ta, and held */
        if (chance(c, 60))
            tn_note(&t, K, 1, 'N', 1), tn_note(&t, K, rint_(c, 5, 6), chance(c, 60) ? 'T' : 't', 0);
        else
            tn_note(&t, K, rint_(c, 5, 6), "TtO"[rint_(c, 0, 2)], 1);
    }
    tn_note(&t, RAGA_NONE, 0, 0, 0);
    c->now += (uint32_t)((close ? 4 : rint_(c, 2, 3)) * TN_PULSE);   /* a breath */
}

static phrase_t tanam_line(comp_t *c)      /* a phrase's swaras: a group sequenced, then the karvai */
{
    static const int GROUP[4] = {3, 4, 5, 7};
    const raga_t *g = G(c);
    phrase_t p = {0};
    int lo = c->plan[c->sec].lo, hi = c->plan[c->sec].hi, gi = rint_(c, 0, 3), gsize, off[7], mn, mx;
    int reps = rint_(c, 3, 4), dir, base, r, j, last_sec = c->sec == c->nsec - 1, karvai, shape;
    dir = last_sec ? -1 : (chance(c, 70) ? 1 : -1);
    for (;;) {
        gsize = GROUP[gi];
        shape = last_sec ? 2 : rint_(c, 0, 4);       /* (the close: a descending run) */
        for (r = 0; r < 4 && SHAPE[gi][shape][gsize - 1] - SHAPE[gi][shape][0] == dir; r++)
            shape = (shape + 1) % 5;              /* (a shape ending a step past its start would repeat a note) */
        mn = mx = 0;
        for (j = 0; j < gsize; j++) {
            off[j] = SHAPE[gi][shape][j] - SHAPE[gi][shape][0];
            mn = off[j] < mn ? off[j] : mn;
            mx = off[j] > mx ? off[j] : mx;
        }
        while (reps > 2 && mx - mn + reps - 1 > hi - lo)
            reps--;
        if (mx - mn + reps - 1 <= hi - lo || gi == 0)
            break;
        gi--;                                     /* (a narrow range: a shorter group) */
    }
    if (V(c)) {
        int attempt;
        for (attempt = 0; attempt < 32; attempt++) {   /* (cornered into a b a b: again, then another group size) */
            p.n = 0;
            if (vtanam(c, &p, attempt >= 8 ? GROUP[rint_(c, 0, 3)] : gsize, reps, dir, lo, hi, last_sec, attempt))
                break;
        }
        if (attempt == 32) {                      /* (a run too long for the range: fewer groups. Saveri's arohana, five
                                                   * swaras an octave, needs one fewer now and then; one group always fits) */
            int rp;
            for (rp = reps; rp > 1; rp--) {
                p.n = 0;
                if (vtanam_scale(c, &p, gsize, rp, dir, lo, hi, last_sec))
                    break;
            }
            if (rp == 1) {
                p.n = 0;
                /* Keep two groups by shortening the motif before giving
                 * up a repetition. A descent can fit where a climb cannot. */
                if (!vtanam_scale(c,&p,3,2,dir,lo,hi,last_sec) &&
                    !vtanam_scale(c,&p,3,2,-dir,lo,hi,last_sec))
                    vtanam_scale(c, &p, gsize, 1, dir, lo, hi, last_sec);
            }
        }
        return p;
    }
    /* the whole sequence inside the range, its highest note on the frontier */
    base = dir > 0 ? hi - mx - (reps - 1) : hi - mx;   /* (a tanam range spans an octave: every sequence fits) */
    if (last_sec)                                 /* the close: the last group's lowest note a step above Sa */
        base = 1 - mn + (reps - 1);
    for (r = 0; r < reps; r++)
        for (j = 0; j < gsize; j++) {
            add(&p, base + off[j] + dir * r);
            p.ms[p.n - 1] = 1;
            p.accent[p.n - 1] = (uint8_t)(j == 0);
        }
    karvai = last_sec ? 0 : nyasa_below(g, p.L[p.n - 1]);
    if (karvai == p.L[p.n - 1])
        karvai = nyasa_below(g, karvai - 1);
    while (karvai == p.L[p.n - 1] || !raga_is_nyasa(g, karvai))   /* (at the floor: the nearest nyasa above) */
        karvai++;
    p.L[p.n] = (int8_t)karvai;
    p.ms[p.n] = last_sec ? 8 : rint_(c, 3, 4);
    p.accent[p.n] = 1;
    p.n++;
    return p;
}

static void tanam_phrase(comp_t *c)
{
    phrase_t p = tanam_line(c);
    int k, last_sec = c->sec == c->nsec - 1, far = p.L[0] - c->last;
    for (k = 0; c->sung && (c->sec || c->phrase) && k < 5 && far * far > 4; k++) {   /* sung on from near the last one's rest */
        phrase_t q = tanam_line(c);
        int d = q.L[0] - c->last;
        if (d * d < far * far)
            p = q, far = d;
    }
    c->last = p.L[p.n - 1];
    if (c->sung)
        sing_tanam(c, &p, last_sec);
    else
        emit(c, &p, PT_TANAM, 1, last_sec ? 4 : 2);
}


/* ------------------------------------------------------------------ in tala --- */
/* Conventions: the eduppu is where the composition's first note falls in the tala; kalpanaswaras, wherever they
 * start, end at that same place, and the line resumes there (Wikipedia: Swara kalpana; Medium/kavyavriksha:
 * Eduppu). Sangatis are progressive variations of the line. A korvai lands on samam. */
#ifndef SWARAM_FULL
#define SWARAM_FULL 1                     /* (0 in the tests of Auto's shorter swaras: tests/run_unit.sh) */
#endif
#define SWARAM_OWN(c) (SWARAM_FULL && !(c)->form && (c)->cfg.stage == CS_SWARAM)   /* the SWARAM stage by itself */
enum { IT_THEME, IT_SANG, IT_SWARA, IT_KORVAI, IT_FINAL, IT_CLOSE, IT_NIRAVAL, IT_TRIK, IT_VARNAM, IT_TURNS, IT_GRAND, IT_VFAST, IT_RAGA, IT_BARE };
static const uint8_t RLEN[6] = {1, 1, 2, 2, 4, 4};   /* each swaram round's passage, in half cycles */
static const uint8_t SECOND[6] = {0, 0, 10, 60, 85, 45};   /* the main piece's: the first speed, then the second */
static const uint8_t FAST[6] = {0, 0, 15, 25, 35, 45}; /* % of aksharas sung in four (intensity grows) */

static const tala_t *TL(const comp_t *c) { return tala_get(c->cfg.tala); }
static int cyc(const comp_t *c) { return tala_cycle_ticks(TL(c)); }

static void nb_add(comp_t *c, const comp_ev_t *e)
{
    if (c->nbn < COMP_NB)
        c->nb[c->nbn++] = *e;
}

static void note(comp_t *c, int L, int dur, int prev, int next, int part, int vel, int accent, int end)
{
    comp_ev_t e = {0};
    e.at = c->t_at;
    e.dur = (uint16_t)dur;
    e.kind = EV_NOTE;
    e.stage = (uint8_t)c->ist;
    e.part = (uint8_t)part;
    e.section = (uint8_t)c->item;
    e.L = (int8_t)L;
    e.prev = (int8_t)prev;
    e.next = (int8_t)next;
    e.vel = (uint8_t)vel;
    e.depth = (uint8_t)c->cfg.gamaka;
    e.accent = (uint8_t)accent;
    e.end = (uint8_t)end;
    e.piece = c->piece;
    e.acc = c->vnote;
    nb_add(c, &e);
    c->t_at += (uint32_t)dur;
}

/* sing a line from the eduppu for `upto` ticks (the whole line, or its opening half or whole cycle) */
static void sing(comp_t *c, const comp_line_t *ln, int upto, int part)
{
    int i, acc = 0, m = 0;
    while (m < ln->n && acc < upto)
        acc += ln->d[m++];
    for (i = 0; i < m; i++) {
        int on_samam = (c->t_at - c->g0) % (uint32_t)cyc(c) == 0;
        note(c, ln->L[i], ln->d[i], i ? ln->L[i - 1] : RAGA_NONE, i + 1 < m ? ln->L[i + 1] : RAGA_NONE, part,
             on_samam ? 108 : 96, 0, i == m - 1);
    }
}

static int nyasa_near(comp_t *c, int cur, int reach, int lo, int hi)   /* a nyasa in lo..hi within reach of cur */
{
    const raga_t *g = G(c);
    int cand[40], k = 0, L;
    for (L = lo; L <= hi && k < 40; L++)
        if (raga_is_nyasa(g, L) && L - cur <= reach && cur - L <= reach)
            cand[k++] = L;
    return k ? cand[rint_(c, 0, k - 1)] : RAGA_NONE;
}

/* the theme: three segments (half a cycle, half, a whole) from the eduppu; the first rises, the second rests on
 * a nyasa, the last on a nyasa of the middle octave; each segment's last note held */
static void swara_path(comp_t *c, int8_t *out, int m, int x, int A, int lo, int hi);

/* the vakra raga's segment: m swaras (m0 wanted, mlo..maxn) from cur to *end in exactly m - 1 moves; when *end
 * cannot be reached so, another nyasa in nlo..nhi, else any note in lo..hi; returns m */
static int vtheme_len(comp_t *c, int cur, int *end, int m0, int mlo, int maxn, int nlo, int nhi, int lo, int hi)
{
    const raga_t *g = G(c);
    raga_reach_t R;
    int pass, e, m, best = -1, bm = 0;
    mlo = mlo < 2 ? 2 : mlo;
    for (pass = 0; pass < 3 &&
                    best < 0; pass++)
        for (e = pass ? lo : *end; e <= (pass ? hi : *end); e++) {
            if (pass == 1 && (e < nlo || e > nhi || !raga_is_nyasa(g, e)))
                continue;
            raga_reach(g, e, &R);
            for (m = mlo; m <= maxn; m++) {       /* (the m nearest the one wanted, a walk with no a b a b) */
                int8_t w[RAGA_MAXPH + 32];
                int budget = 1500;
                w[0] = (int8_t)cur;
                if (raga_can(g, &R, cur, m - 1) && (best < 0 || (m - m0) * (m - m0) < (bm - m0) * (bm - m0) ||
                                                     (pass && chance(c, 30))) &&
                    (m < 2 || vdfs(c, &R, w, 1, m, e, lo, hi, 1, &budget)))
                    best = e, bm = m;
            }
        }
    if (best < 0)                                 /* (never: some note is reachable in exactly maxn - 1 moves) */
        return m0;
    *end = best;
    return bm;
}

/* the player's line as the theme (comp_adopt). Its swaras stay its own: one outside the theme's range moves by octaves,
 * a repeat is one swara held, and a vakra raga's move is made by the raga's own path. A line shorter than a half or a
 * quarter of the two cycles is stated twice or four times (the third of four a step up, where the raga is not vakra),
 * each statement's last swara holding what is left; the last comes to rest on a nyasa of the middle octave.
 * 0 where it cannot fit: the theme is then the raga's own */
typedef struct { int8_t L[COMP_LINE]; int d[COMP_LINE]; int n; } uline_t;

static int uadd(comp_t *c, uline_t *u, int x, int d, int lo, int hi)   /* x, by the raga's path; 0 no way there */
{
    const raga_t *g = G(c);
    phrase_t path;
    int k;
    if (u->n && u->L[u->n - 1] == x) {
        u->d[u->n - 1] += d;
        return 1;
    }
    path.n = 0;
    if (u->n && V(c) && !raga_ok(g, u->L[u->n - 1], x)) {
        if (!route(g, u->L[u->n - 1], x, lo, hi, &path))
            return 0;
        path.n--;                                 /* (its last is x) */
    }
    if (u->n + path.n >= COMP_LINE)
        return 0;
    for (k = 0; k < path.n; k++)
        u->L[u->n] = path.L[k], u->d[u->n++] = 1;
    u->L[u->n] = (int8_t)x, u->d[u->n++] = d;
    return 1;
}

static int ufit(uline_t *u, int hold, int len)    /* the line in len half aksharas, swara `hold` taking the slack */
{
    int i, k, sum = 0, total = 0;
    if (u->n > len)
        return 0;
    for (i = 0; i < u->n; i++)
        total += u->d[i];
    for (i = 0; i < u->n; i++) {
        if (total > len)                          /* (too long: shorter, each half an akshara at least) */
            u->d[i] = u->d[i] * len / total > 1 ? u->d[i] * len / total : 1;
        sum += u->d[i];
    }
    for (; sum > len; sum--) {                    /* (rounding: the longest gives way) */
        for (k = 0, i = 1; i < u->n; i++)
            k = u->d[i] > u->d[k] ? i : k;
        u->d[k]--;
    }
    u->d[hold] += len - sum;
    return 1;
}

static int user_theme(comp_t *c)
{
    const raga_t *g = G(c);
    const comp_line_t *in = &c->user;
    int n = g->n, lo = clampi(-3, lowest(g), 0), hi = V(c) ? highest(g) : clampi(n + 2, n, highest(g));
    int U = 4 * TL(c)->aksharas, len, times, i, k, j, best = 999, shift = 0, total, top;
    uline_t u = {0}, out;
    for (k = 0; k < 5; k++) {                     /* the octave most of the line fits in, as played first */
        static const int8_t OCT[5] = {0, -1, 1, -2, 2};
        int off = 0;
        for (i = 0; i < in->n; i++)
            off += in->L[i] + OCT[k] * n < lo || in->L[i] + OCT[k] * n > hi;
        if (off < best)
            best = off, shift = OCT[k] * n;
    }
    for (i = 0; i < in->n; i++) {
        int x = in->L[i] + shift, d = in->d[i] ? in->d[i] : 1;
        while (x < lo)
            x += n;
        while (x > hi)
            x -= n;
        /* (the eduppu: a swara the rounds can come home to) */
        if (!u.n && V(c) && !(route(g, 0, x, lowest(g), highest(g), 0) && route(g, x, 0, lowest(g), highest(g), 0)))
            continue;
        uadd(c, &u, x, d, lo, hi);                /* (no way there in the raga inside the range: left out) */
    }
again:
    if (u.n < 3)
        return 0;
    for (total = 0, top = -99, i = 0; i < u.n; i++)
        total += u.d[i], top = u.L[i] > top ? u.L[i] : top;
    for (len = U / 4; len <= U; len *= 2) {       /* the shortest place that holds it */
        if (total > len && len < U)
            continue;
        times = U / len;
        out.n = 0;
        for (j = 0; j < times; j++) {
            uline_t s = u;
            int up = times == 4 && j == 2 && !V(c) && top < hi, hold = s.n - 1;
            for (i = 0; i < s.n; i++)
                s.L[i] = (int8_t)(s.L[i] + up);
            if (j < times - 1) {                  /* on to the next statement's first swara */
                if (V(c) && s.L[hold] != u.L[0]) {
                    if (!uadd(c, &s, u.L[0], 1, lo, hi))
                        break;
                    s.n--;                        /* (which is the next statement's own) */
                }
            } else if (!(s.L[hold] >= 0 && s.L[hold] < n && raga_is_nyasa(g, s.L[hold]))) {
                int end = RAGA_NONE;
                for (k = 1; end == RAGA_NONE && k <= hi - lo; k++)
                    end = nyasa_near(c, s.L[hold], k, 0, n - 1);
                if (end == RAGA_NONE)
                    break;
                if (!V(c))                        /* (step by step) */
                    while (s.L[s.n - 1] + (end > s.L[s.n - 1] ? 1 : -1) != end && s.n < COMP_LINE - 1)
                        uadd(c, &s, s.L[s.n - 1] + (end > s.L[s.n - 1] ? 1 : -1), 1, lo, hi);
                if (!uadd(c, &s, end, 2, lo, hi))
                    break;
                hold = s.n - 1;
            }
            if (!ufit(&s, hold, len) || out.n + s.n > COMP_LINE)
                break;
            for (i = 0; i < s.n; i++)
                if (out.n && out.L[out.n - 1] == s.L[i])
                    out.d[out.n - 1] += s.d[i];
                else
                    out.L[out.n] = s.L[i], out.d[out.n++] = s.d[i];
        }
        if (j == times)
            break;
    }
    if (len > U || out.n < 3) {                   /* (more than two cycles hold: its opening, a swara fewer) */
        u.n--;
        goto again;
    }
    for (i = 0; i < out.n; i++)
        while (out.d[i] * PULSE > 240) {          /* (a swara's ticks fit a byte: the shortest shares a long hold) */
            for (k = 0, j = 1; j < out.n; j++)
                k = out.d[j] < out.d[k] ? j : k;
            out.d[k]++, out.d[i]--;
        }
    c->theme.n = out.n;
    for (i = 0; i < out.n; i++)
        c->theme.L[i] = out.L[i], c->theme.d[i] = (uint8_t)(out.d[i] * PULSE);
    return 1;
}

static void walk_theme(comp_t *c)
{
    const raga_t *g = G(c);
    int n = g->n, lo = clampi(-3, lowest(g), 0), hi = clampi(n + 2, n, highest(g));
    /* Bageshri: tara Ga must have tara Ma available for its resolution. */
    if (g==raga_get(38)) hi=n+3;
    if (g>=raga_get(39) && V(c)) hi=highest(g);
    int a = TL(c)->aksharas, s, cur = nyasa_below(g, rint_(c, 0, n / 2 + 1)), prevend = 0;
    comp_line_t *ln = &c->theme;
    ln->n = 0;
    for (s = 0; s < 3; s++) {
        int len = s == 2 ? 2 * a : a;             /* (half-akshara units: a cycle is 2a of them) */
        int maxn = len - 1, top = s ? hi : n, end, m = 0, i, slack, guard, dist;
        int8_t L[RAGA_MAXPH + 32];
        uint8_t d[RAGA_MAXPH + 32];
        if (s && V(c)) {                          /* a move on from the last segment's rest */
            int8_t mv[RAGA_NMOVES];
            int nm = vmoves(c, prevend, lo, top, mv), up = chance(c, 60), k;
            cur = mv[rint_(c, 0, nm - 1)];        /* (every note has a move in the theme's range) */
            for (k = 0; k < nm; k++)
                if ((mv[k] - prevend) * (up ? 1 : -1) > 0 && chance(c, 50))
                    cur = mv[k];
        } else if (s) {                           /* a step on from the last segment's rest */
            cur = prevend + (chance(c, 60) ? 1 : -1);
            cur = cur < lo ? lo + 1 : cur;        /* (lo is below Sa: a rest on lo is mandra, step up) */
        } else {                                  /* the opening: a signature phrase of the raga when one fits */
            int tries;
            for (tries = 0; tries < 6 && !m; tries++) {
                m = raga_prayoga(g, rint_(c, 0, RAGA_NPRAY - 1), L, RAGA_MAXPH);
                if (m < 3 || m > maxn || L[0] > n / 2 + 1)
                    m = 0;
                for (i = 0; i < m; i++)
                    if (L[i] < lo || L[i] > n)
                        m = 0;
            }
        }
        if (!m) {                                 /* else a walk of the raga to the segment's rest */
            if (s == 0) {
                end = clampi(cur + rint_(c, -1, maxn - 1), lo, n);   /* (it rises: lines open upward) */
                end = end == cur ? cur + 1 : end;
            } else                                /* a nyasa; the last, one of the middle octave */
                end = nyasa_near(c, cur, maxn - 1, s == 2 ? 0 : lo, s == 2 ? n - 1 : n);
            if (end == RAGA_NONE)
                end = nyasa_near(c, cur, maxn - 1, lo, hi);
            if (end == RAGA_NONE)
                end = cur;
            dist = end > cur ? end - cur : cur - end;
            m = rint_(c, (len + 1) / 2 > dist / 2 + 1 ? (len + 1) / 2 : dist / 2 + 1, maxn);
            if (dist == 0 && m == 2)
                m = 3;
            if (V(c))
                m = vtheme_len(c, cur, &end, m, (len + 1) / 2, maxn, s == 2 ? 0 : lo, s == 2 ? n - 1 : n, lo, top);
            swara_path(c, L, m, cur, end, lo, top);
        }
        for (i = 0; i < m; i++)
            d[i] = 1;
        slack = len - m;
        d[m - 1] = (uint8_t)(d[m - 1] + (slack < 3 ? slack : rint_(c, 1, 3)));   /* each segment's rest held */
        slack = len;
        for (i = 0; i < m; i++)
            slack -= d[i];
        for (guard = 0; slack > 0 && guard < 200; guard++) {   /* the rest lengthens swaras that bear dwelling */
            i = rint_(c, 0, m - 1);
            if (d[i] < (i == m - 1 ? 6 : raga_is_nyasa(g, L[i]) || raga_is_jiva(g, L[i]) ? 4 : 2)) {
                d[i]++;
                slack--;
            }
        }
        d[m - 1] = (uint8_t)(d[m - 1] + slack);
        for (i = 0; i < m && ln->n < COMP_LINE; i++) {
            ln->L[ln->n] = L[i];
            ln->d[ln->n] = (uint8_t)(d[i] * PULSE);
            ln->n++;
        }
        prevend = L[m - 1];
    }
}

static void make_theme(comp_t *c)
{
    uint32_t rng0 = c->rng;
    int tries, i, high;
    if (c->user.n >= 3 && c->user_raga == c->cfg.raga && !c->mangalam && user_theme(c))
        return;
    c->rng = rng0;                                /* (no line, or none that fits: as if never asked) */
    for (tries = 0; tries < 24; tries++) {        /* a vakra raga's walks need the register up to tara Pa to come back
                                                   * from; a line that goes there is drawn again: tara Ma at most */
        walk_theme(c);
        for (high = i = 0; i < c->theme.n; i++)
            high |= V(c) && raga_cents(G(c), c->theme.L[i]) > 1850.0f;
        if (!high)
            return;
    }
}

static int trill_at(const int8_t *L, int n, int i);

/* the vakra raga's sangati: the swaras between s->L[i] and s->L[i + w] (w = 1..8) sung anew along its moves, `extra`
 * more of them (extra 1: the new one takes `ins` ticks of swara i, the others keep their lengths); changed, no new
 * a b a b; returns 1 when done */
static int vrepath(comp_t *c, comp_line_t *s, int i, int extra, int ins, int lo, int hi)
{
    const raga_t *g = G(c);
    raga_reach_t R;
    int w, tries, k;
    for (w = 1; w <= 8; w++) {
        if (i + w >= s->n || w - 1 + extra < 1 || s->n + extra > COMP_LINE)
            continue;
        raga_reach(g, s->L[i + w], &R);
        if (!raga_can(g, &R, s->L[i], w + extra))
            continue;
        for (tries = 0; tries < 8; tries++) {
            comp_line_t t = *s;
            int8_t seg[12];
            vpath(c, seg, w + extra + 1, s->L[i], s->L[i + w], lo, hi);
            for (k = s->n - 1; k >= i + w; k--) {     /* (the rest moves on by extra) */
                t.L[k + extra] = s->L[k];
                t.d[k + extra] = s->d[k];
            }
            for (k = 1; k < w + extra; k++) {
                t.L[i + k] = seg[k];
                t.d[i + k] = extra && k == 1 ? (uint8_t)ins : s->d[i + k - extra];
            }
            t.d[i] = (uint8_t)(s->d[i] - (extra ? ins : 0));
            t.n = s->n + extra;
            for (k = 0; k < t.n && t.L[k] == s->L[k]; k++)
                ;
            if (k == t.n && !extra)                   /* (the same: no variation) */
                continue;
            for (k = i; k <= i + w + extra; k++)
                if (trill_at(t.L, t.n, k))
                    break;
            if (k <= i + w + extra)
                continue;
            *s = t;
            return 1;
        }
    }
    return 0;
}

static int leap(int a, int b) { return b - a > 5 || a - b > 5; }   /* too wide for a variation to add to its line */

static int split(comp_t *c, comp_line_t *s, int fast)   /* a long note becomes itself and a neighbour */
{
    const raga_t *g = G(c);
    int lo = clampi(-3, lowest(g), 0), hi = clampi(g->n + 2, g->n, highest(g));
    int cand[COMP_LINE], k = 0, i, j, nb, want = fast ? PULSE : 2 * PULSE;
    if (s->n >= COMP_LINE)
        return 0;
    for (i = 0; i + 1 < s->n; i++)                /* (never the last: the line keeps its last swara) */
        if (fast ? s->d[i] == want : s->d[i] >= want)
            cand[k++] = i;
    if (!k)
        return 0;
    if (V(c)) {                                   /* the vakra raga: a swara more, sung along its moves */
        for (j = k - 1; j >= 0; j--) {            /* (the candidates in a random order) */
            int q = rint_(c, 0, j), tmp = cand[j];
            cand[j] = cand[q];
            cand[q] = tmp;
            if (vrepath(c, s, cand[j], 1, fast ? PULSE / 2 : PULSE, lo, hi))
                return 1;
        }
        return 0;
    }
    i = cand[rint_(c, 0, k - 1)];
    {   /* a swara between: a step, else a skip, on either side; never a neighbour's (no repeat, no trill) */
        static const int8_t OFF[4] = {1, -1, 2, -2};
        int f = chance(c, 50), q;
        nb = RAGA_NONE;
        if (V(c)) {                               /* the vakra raga: a move from it that moves on to the next */
            int8_t mv[RAGA_NMOVES], ok[RAGA_NMOVES];
            int nm = vmoves(c, s->L[i], lo, hi, mv), no = 0;
            for (q = 0; q < nm; q++)
                if (mv[q] != s->L[i + 1] && (i == 0 || mv[q] != s->L[i - 1]) && raga_ok(g, mv[q], s->L[i + 1]))
                    ok[no++] = mv[q];
            if (no)
                nb = ok[rint_(c, 0, no - 1)];
        }
        for (q = V(c) ? 4 : 0; q < 4 && nb == RAGA_NONE; q++) {
            int t = s->L[i] + (f ? -OFF[q] : OFF[q]);
            if (t != s->L[i + 1] && (i == 0 || t != s->L[i - 1]) && t >= lo && t <= hi && !leap(t, s->L[i + 1]))
                nb = t;
        }
        if (nb == RAGA_NONE)
            return 0;
    }
    for (j = s->n; j > i + 1; j--) {
        s->L[j] = s->L[j - 1];
        s->d[j] = s->d[j - 1];
    }
    s->n++;
    s->L[i + 1] = (int8_t)nb;
    s->d[i + 1] = (uint8_t)(fast ? PULSE / 2 : PULSE);
    s->d[i] = (uint8_t)(s->d[i] - s->d[i + 1]);
    return 1;
}

static int trill_at(const int8_t *L, int n, int i)   /* a b a b in a window holding position i */
{
    int j;
    for (j = i - 3; j <= i; j++)
        if (j >= 0 && j + 3 < n && L[j] == L[j + 2] && L[j + 1] == L[j + 3])
            return 1;
    return 0;
}

static void vary(comp_t *c, comp_line_t *s)       /* no room for more swaras: an inner swara sung differently */
{
    const raga_t *g = G(c);
    int lo = clampi(-3, lowest(g), 0), hi = clampi(g->n + 2, g->n, highest(g)), tries;
    for (tries = 0; tries < 32 && s->n >= 3; tries++) {
        int i = rint_(c, 1, s->n - 2), t = s->L[i] + (chance(c, 50) ? 1 : -1) * rint_(c, 1, 2), was = s->L[i];
        if (V(c)) {                               /* the vakra raga: inner swaras sung anew along its moves */
            if (vrepath(c, s, i - 1, 0, 0, lo, hi))
                return;
            continue;
        }
        if (t == s->L[i - 1] || t == s->L[i + 1] || t < lo || t > hi || leap(s->L[i - 1], t) || leap(t, s->L[i + 1]))
            continue;
        s->L[i] = (int8_t)t;
        if (!trill_at(s->L, s->n, i))             /* (no new trill: else try another) */
            return;
        s->L[i] = (int8_t)was;
    }
}

static int sangati_turn(comp_t *c, comp_line_t *s);

/* sangati k builds on sangati k-1: more swaras between the theme's own, the last with quick flourishes */
static void make_sangati(comp_t *c, int k)
{
    int j, done = 0;
    if (k <= 1)
        c->sang = c->theme, c->sang_own = 0;
    if (c->form && k >= 2 && !c->sang_own)        /* (a concert: the idea of its alapana, or the player's line, sung in it) */
        done = c->sang_own = (uint8_t)sangati_turn(c, &c->sang);
    for (j = 0; j < (k == 1 ? 1 : 2); j++)
        done += split(c, &c->sang, 0);
    if (k >= 3 && TL(c)->gati == 4)               /* (four to an akshara: only where the nadai counts in four) */
        for (j = 0; j < 2; j++)
            done += split(c, &c->sang, 1);
    if (!done)
        vary(c, &c->sang);
    c->sang_k = k;
}

static int reach(int d, int r)                    /* r more moves of 1 or 2 can cover d, ending on a new note */
{
    d = d < 0 ? -d : d;
    return r == 0 ? d == 0 : 2 * r >= d && !(d == 0 && r == 1);
}

/* m swaras from x to A: runs that keep their direction, now and then a skip, never a repeat or a trill */
static void swara_path(comp_t *c, int8_t *out, int m, int x, int A, int lo, int hi)
{
    int j, dir = A >= x ? 1 : -1;
    if (V(c)) {
        vpath(c, out, m, x, A, lo, hi);
        return;
    }
    out[0] = (int8_t)x;
    for (j = 1; j < m; j++) {
        int r = m - 1 - j, mv[4], k, y = RAGA_NONE, pass;   /* (r: moves left after this one) */
        if (chance(c, 25))
            dir = -dir;
        mv[0] = dir * (chance(c, 15) ? 2 : 1);    /* (preferred first; every move of one or two stays possible) */
        mv[1] = dir * (mv[0] == dir ? 2 : 1);
        mv[2] = -dir;
        mv[3] = -2 * dir;
        for (pass = 0; pass < 3 && y == RAGA_NONE; pass++)   /* (cornered: first the trill rule gives way, then the range) */
            for (k = 0; k < 4 && y == RAGA_NONE; k++) {
                int t = x + mv[k];
                if ((pass < 2 && (t < lo || t > hi)) || !reach(t - A, r))
                    continue;
                if (pass == 0 && j >= 3 && out[j - 3] == out[j - 1] && out[j - 2] == t)
                    continue;
                y = t;
            }
        if (y == RAGA_NONE)
            y = x + (A > x ? 1 : A < x ? -1 : 1);
        dir = y > x ? 1 : -1;
        out[j] = (int8_t)y;
        x = y;
    }
    out[m - 1] = (int8_t)A;
}

static int trill(const int8_t *L, int n)          /* a b a b anywhere in the line */
{
    int i;
    for (i = 3; i < n; i++)
        if (L[i] == L[i - 2] && L[i - 1] == L[i - 3])
            return 1;
    return 0;
}

/* prayoga i of the raga, if a kalpanaswaram passage may carry it: in lo..hi, moves of one or two, no a b a b */
static int swara_prayoga(const raga_t *g, int i, int8_t *ph, int lo, int hi)
{
    int k = raga_prayoga(g, i, ph, RAGA_MAXPH), j;
    for (j = 0; j < k; j++)
        if (ph[j] < lo || ph[j] > hi || (j && !raga_prayoga_ok(g, ph[j - 1], ph[j])))   /* (vakra: its move, or its
                                                                                          * prayoga's: Saveri's D M) */
            return 0;
    return trill(ph, k) ? 0 : k;
}

/* the player's own turns (comp_adopt): up to RAGA_NPRAY of the line's stretches of four to six swaras (three where it
 * has no longer), in any octave, that a passage may carry as it may a prayoga: moves of one or two (vakra: the
 * raga's), no a b a b */
#define OWN_MAX 6
typedef struct { int8_t L[RAGA_NPRAY][OWN_MAX]; int n[RAGA_NPRAY]; } own_t;

static int own_turns(comp_t *c, own_t *o, int lo, int hi)
{
    const raga_t *g = G(c);
    int8_t u[16], w[OWN_MAX];
    int nu = 0, i, k, j, oc, len, seen = 0, line = c->user.n >= 3 && c->user_raga == c->cfg.raga;
    const int8_t *from = line ? c->user.L : c->idea;   /* (a concert: else the idea its alapana grew) */
    int nf = line ? c->user.n : c->form && !(c->form == CF_MAIN && c->cfg.raga != c->ask.raga) ? c->nidea : 0;   /* (the idea is the main raga's) */
    for (i = 0; i < RAGA_NPRAY; i++)
        o->n[i] = 0;
    if (nf < 3)
        return 0;
    for (i = 0; i < nf && nu < 16; i++)
        if (!nu || u[nu - 1] != from[i])          /* (a repeat: one swara) */
            u[nu++] = from[i];
    for (len = OWN_MAX; len >= 3 && (len > 3 || !seen); len--)
        for (i = 0; i + len <= nu; i++)
            for (oc = -2; oc <= 2; oc++) {
                for (j = 0; j < len; j++) {
                    int x = u[i + j] + oc * g->n, d = j ? x - w[j - 1] : 1;
                    if (x < lo || x > hi || (j && (V(c) ? !raga_ok(g, w[j - 1], x) : d > 2 || d < -2)))
                        break;
                    w[j] = (int8_t)x;
                }
                if (j < len || trill(w, len))
                    continue;
                k = seen < RAGA_NPRAY ? seen : rint_(c, 0, seen);   /* (each stretch as likely as another) */
                seen++;
                if (k >= RAGA_NPRAY)
                    continue;
                for (j = 0; j < len; j++)
                    o->L[k][j] = w[j];
                o->n[k] = len;
            }
    return seen;
}

static int line_turn(comp_t *c, int8_t *M, int lo, int hi)   /* one of the player's turns in lo..hi: its swaras, 0: none */
{
    own_t o;
    int i, k;
    if (c->user.n < 3 || c->user_raga != c->cfg.raga || !(k = own_turns(c, &o, lo, hi)))
        return 0;
    k = rint_(c, 0, (k < RAGA_NPRAY ? k : RAGA_NPRAY) - 1);
    for (i = 0; i < o.n[k]; i++)
        M[i] = o.L[k][i];
    return o.n[k];
}

static int carried(const comp_t *c, const own_t *o, int i, int8_t *ph, int lo, int hi)   /* phrase i, the raga's or the
                                                                                          * player's */
{
    int j;
    if (!o)
        return swara_prayoga(G(c), i, ph, lo, hi);
    for (j = 0; j < o->n[i]; j++)
        ph[j] = o->L[i][j];
    return o->n[i];
}

/* m swaras from x (or, the prayoga opening the passage, from a swara a move from prev) to A with one of the raga's
 * prayogas inside (a passage of a cycle or more: the raga named in it), or one of the player's turns (own); returns the
 * swaras up to the phrase's end, 0 when none fits */
static int prayoga_path(comp_t *c, int8_t *out, int m, int prev, int x, int A, int lo, int hi, const own_t *own)
{
    const raga_t *g = G(c);
    int8_t ph[RAGA_MAXPH];
    int cand[RAGA_NPRAY * 137], nc = 0, i, k, i0, pick, d, v = V(c);   /* (m <= 136: a round's swaras; i * 256 + i0) */
    raga_reach_t RA, RP;
    if (v)
        raga_reach(g, A, &RA);
    for (i = 0; i < RAGA_NPRAY; i++) {
        k = carried(c, own, i, ph, lo, hi);
        if (v && k)
            raga_reach(g, ph[0], &RP);
        for (i0 = 0; k && i0 + k <= m; i0++) {
            d = ph[0] - prev;
            if (v ? (i0 == 0 ? !raga_ok(g, prev, ph[0]) : !raga_can(g, &RP, x, i0))
                  : (i0 == 0 ? d == 0 || d > 2 || d < -2 : !reach(ph[0] - x, i0)))
                continue;
            if (i0 + k == m ? ph[k - 1] != A : v ? !raga_can(g, &RA, ph[k - 1], m - i0 - k)
                                                 : !reach(A - ph[k - 1], m - i0 - k))
                continue;
            cand[nc++] = i * 256 + i0;
        }
    }
    if (!nc)
        return 0;
    if (v) {                                      /* the vakra raga: walks searched in place, no a b a b across
                                                   * the prayoga's joins either; a few candidates tried */
        int tries, keep = vntail, ok;
        int8_t kt[2] = {vtail[0], vtail[1]};
        for (tries = 0; tries < 8; tries++) {
            int b1 = 3000, b2 = 3000;
            pick = cand[rint_(c, 0, nc - 1)];
            i0 = pick % 256;
            k = carried(c, own, pick / 256, ph, lo, hi);
            out[0] = (int8_t)x;
            ok = 1;
            if (i0) {
                vntail = k >= 3 ? 2 : k - 1;
                vtail[0] = ph[1 < k ? 1 : 0];
                vtail[1] = ph[2 < k ? 2 : 0];
                raga_reach(g, ph[0], &RP);
                ok = vdfs(c, &RP, out, 1, i0 + 1, ph[0], lo, hi, 1, &b1);
                vntail = keep, vtail[0] = kt[0], vtail[1] = kt[1];
            }
            for (i = 0; ok && i < k; i++)
                out[i0 + i] = ph[i];
            if (ok && i0 && trill(out, i0 + k))
                ok = 0;
            if (ok && i0 + k < m)
                ok = vdfs(c, &RA, out, i0 + k, m, A, lo, hi, 1, &b2);
            if (ok)
                return i0 + k;
        }
        return 0;
    }
    pick = cand[rint_(c, 0, nc - 1)];
    i0 = pick % 256;
    k = carried(c, own, pick / 256, ph, lo, hi);
    if (i0)
        swara_path(c, out, i0 + 1, x, ph[0], lo, hi);
    for (i = 0; i < k; i++)
        out[i0 + i] = ph[i];
    if (i0 + k < m)
        swara_path(c, out + i0 + k - 1, m - i0 - k + 1, ph[k - 1], A, lo, hi);
    return i0 + k;
}

/* the same with one of the player's turns in it, then, where the passage has room, one of the raga's prayogas */
static int own_path(comp_t *c, int8_t *out, int m, int prev, int x, int A, int lo, int hi, const own_t *own)
{
    int8_t mv[RAGA_NMOVES], w[200];
    int e = prayoga_path(c, out, m, prev, x, A, lo, hi, own), nm = 0, rest = m - e, i, y;
    raga_reach_t R;
    if (!e || rest < 6)
        return e;
    if (V(c)) {
        raga_reach(G(c), A, &R);
        nm = vmoves(c, out[e - 1], lo, hi, mv);
    } else
        for (i = -1; i <= 1; i += 2)
            if (out[e - 1] + i >= lo && out[e - 1] + i <= hi)
                mv[nm++] = (int8_t)(out[e - 1] + i);
    if (!nm)
        return e;
    y = mv[rint_(c, 0, nm - 1)];
    if ((V(c) ? raga_can(G(c), &R, y, rest - 1) : reach(A - y, rest - 1)) &&
        prayoga_path(c, w, rest, out[e - 1], y, A, lo, hi, 0))
        for (i = 0; i < rest; i++)
            out[e + i] = w[i];
    return e;
}

/* a stretch of the line sung anew with a turn of the idea in it, in even swaras, between two swaras of the line that stay in
 * their places in the tala: after its middle if it can, never its last swara */
static int sangati_turn(comp_t *c, comp_line_t *s)
{
    const raga_t *g = G(c);
    int lo = clampi(-3, lowest(g), 0), hi = clampi(g->n + 2, g->n, highest(g)), tries, i, j, k, m, at, len = 0;
    own_t own;
    int8_t out[13];
    vntail = 0;
    if (!own_turns(c, &own, lo, hi))
        return 0;
    for (i = 0; i < s->n; i++)
        len += s->d[i];
    for (tries = 0; tries < 48; tries++) {
        comp_line_t t = *s;
        i = rint_(c, 0, s->n - 2), j = rint_(c, i + 1, s->n - 1);
        for (at = 0, k = 0; k < i; k++)
            at += s->d[k];
        for (m = 0; k < j; k++)
            m += s->d[k];
        if (at % PULSE || m % PULSE || m < 4 * PULSE || m > 12 * PULSE || (tries < 32 && at * 2 < len))
            continue;
        m /= PULSE;
        if (s->n - (j - i) + m > COMP_LINE || !own_path(c, out, m + 1, i ? s->L[i - 1] : s->L[i] - 1, s->L[i], s->L[j], lo, hi, &own) ||
            out[0] != s->L[i])
            continue;
        t.n = s->n - (j - i) + m;
        for (k = 0; k < m; k++)
            t.L[i + k] = out[k], t.d[i + k] = PULSE;
        for (k = j; k < s->n; k++)
            t.L[i + m + k - j] = s->L[k], t.d[i + m + k - j] = s->d[k];
        for (k = i; k <= i + m && !trill_at(t.L, t.n, k); k++)
            ;
        if (k <= i + m)
            continue;
        *s = t;
        return 1;
    }
    return 0;
}

static int trill(const int8_t *L, int n);

static int entered(const comp_t *c, int L, int lo, int hi)   /* some note in lo..hi moves to L */
{
    int a;
    for (a = lo; a <= hi; a++)
        if (raga_ok(G(c), a, L))
            return 1;
    return 0;
}

/* the vakra raga's korvai phrase: kp swaras ending on A (exactly kp - 1 moves), its first mostly above A (falling
 * onto it) and, where the raga allows (Sri's steps keep their parity: an odd phrase cannot), a move on from A, so
 * the three statements join; returns kp (a length 3..top some phrase has) */
static int vkorvai(comp_t *c, int8_t *ph, int kp, int top, int A, int lo, int hi)
{
    const raga_t *g = G(c);
    raga_reach_t R;
    int8_t cand[64];
    int k, nc, tries, pass, t0 = 0, p0 = 0, want = kp, first = 0;
    raga_reach(g, A, &R);
    for (;;) {                                    /* (a length whose phrases all trill, as Saveri's R S R S: the next) */
        nc = 0;
        for (pass = p0; pass < 2 && !nc; pass++)
            for (tries = pass == p0 ? t0 : 0; tries <= top - 3 && !nc; tries++) {
                int len = 3 + (want - 3 + tries) %
                          (top - 2);
                for (k = lo; k <= hi && nc < 64; k++)
                    if (k != A && raga_can(g, &R, k, len - 1) && (pass || raga_ok(g, A, k)) && entered(c, k, lo, hi))
                        cand[nc++] = (int8_t)k;
                if (nc)
                    kp = len, p0 = pass, t0 = tries + 1;
            }
        if (!nc) {
            if (first)                            /* (every length trills: the last one tried stands) */
                break;
            for (k = 0; k < kp; k++)              /* (never: every note is some moves from A) */
                ph[k] = (int8_t)A;
            return kp;
        }
        if (!first)
            first = kp;
        for (tries = 0; tries < 48; tries++) {    /* (sung thrice: no a b a b in it or across its joins) */
            int8_t three[24];
            int8_t up[64];
            int nu = 0;
            for (k = 0; k < nc; k++)              /* (mostly from above: it falls onto A) */
                if (cand[k] > A)
                    up[nu++] = cand[k];
            ph[0] = nu && tries < 32 && chance(c, 85) ? up[rint_(c, 0, nu - 1)] : cand[rint_(c, 0, nc - 1)];
            /* A scale can reach the landing only by leaving the vocal
             * register. Reject that route before repeating it three times. */
            if (g<=raga_get(18)) {             /* preserve the original concert sequences */
                vpath(c,ph,kp,ph[0],A,lo,hi);
            } else {
                int budget=256;
                if (!vdfs(c,&R,ph,1,kp,A,lo,hi,1,&budget))
                    continue;
            }
            for (k = 0; k < 3 * kp; k++)
                three[k] = ph[k % kp];
            if (!trill(three, 3 * kp))
                return kp;
        }
    }
    return kp;
}

/* the vakra raga's swaras of a round: the lengths in d (m of them: the landing added when not the korvai), and in L
 * the walk's first swara (a move on from prev) and its last: a swara that moves to the theme's first (L0), or, before
 * the korvai, to the korvai's first (k0); exactly m - 1 moves apart. Where no pair is, a karvai: two swaras on an
 * akshara become one held (Sri moves in steps that keep their parity: one swara fewer), or four quick ones, or a
 * held one two */
static int vround(comp_t *c, int8_t *L, uint8_t *d, int *pm, int prev, int L0, int k0, int k1, int mora, int fin,
                   int lo, int hi)
{
    const raga_t *g = G(c);
    raga_reach_t R;
    int8_t mv[RAGA_NMOVES], tg[RAGA_NMOVES * 2], px[64], pt[64];
    int m = *pm, nm, nt = 0, k, i, q, np, fix, back = mora ? k0 : L0;
    if (!mora)
        d[m++] = (uint8_t)fin;
    for (i = lo; i <= hi && nt < 2 * RAGA_NMOVES; i++)   /* the walk's last: what moves on to back */
        if (raga_ok(g, i, back) && (i != k1 || !nt))   /* (not the korvai's second: no a b a b at the join) */
            tg[nt++] = (int8_t)i;
    if (nt > 1 && tg[0] == k1)
        tg[0] = tg[--nt];
    nm = vmoves(c, prev, lo, hi, mv);
    for (fix = 0; fix < 8; fix++) {
        int dmin = RAGA_RMAX + 1, want, j = -1;
        uint32_t at;
        for (q = 0, np = 0; q < nt; q++) {        /* (pairs a walk joins with no a b a b: tried, not just counted) */
            raga_reach(g, tg[q], &R);
            for (k = 0; k < nm && np < 64; k++) {
                int8_t w[200];
                int budget = 2000, dd = vdist(g, &R, mv[k]);
                dmin = dd < dmin ? dd : dmin;
                w[0] = mv[k];
                vntail = mora ? 2 : 0;
                vtail[0] = (int8_t)k0;
                vtail[1] = (int8_t)k1;
                if (raga_can(g, &R, mv[k], m - 1) && (m < 2 || vdfs(c, &R, w, 1, m, tg[q], lo, hi, 1, &budget)))
                    px[np] = mv[k], pt[np++] = tg[q];
            }
        }
        vntail = 0;
        if (np || m < 3)
            break;
        /* no walk: more swaras where the landing is too far (four quick on an akshara of two, a held one as two),
         * else one fewer or one more (Sri's moves keep their parity): two on an akshara held as one, a held one as
         * two, four quick held as one */
        want = dmin > m - 1 ?
               (dmin -
                (m - 1) >= 2 && TL(c)->gati == 4 ? 2 : 1)
               : (m - 2 >= dmin ? -1 : 1);
        for (i = 0, at = c->t_at; i + 2 < m && want == 2; at += d[i], i++)
            if (d[i] == PULSE && d[i + 1] == PULSE && (at - c->g0) % TALA_TPA == 0 && (j < 0 || chance(c, 40)))
                j = i;
        if (j >= 0) {                             /* +2: an akshara of two sung as four */
            for (i = m - 1; i > j + 1; i--)
                d[i + 2] = d[i];
            d[j] = d[j + 1] = d[j + 2] = d[j + 3] = PULSE / 2;
            m += 2;
            continue;
        }
        for (i = 0, at = c->t_at; i + 2 < m && want == -1; at += d[i], i++)
            if (d[i] == PULSE && d[i + 1] == PULSE && (at - c->g0) % TALA_TPA == 0 && (j < 0 || chance(c, 40)))
                j = i;
        if (j >= 0) {                             /* -1: two on an akshara held as one */
            d[j] = 2 * PULSE;
            for (i = j + 1; i + 1 < m; i++)
                d[i] = d[i + 1];
            m--;
            continue;
        }
        for (i = 0; i + 1 < m && j < 0; i++)      /* +1: a held one sung as two */
            if (d[i] == 2 * PULSE)
                j = i;
        if (j >= 0) {
            for (i = m; i > j; i--)
                d[i] = d[i - 1];
            m++;
            d[j] = d[j + 1] = PULSE;
            continue;
        }
        for (i = 0, at = c->t_at, j = -1; i + 4 < m && j < 0; at += d[i], i++)   /* -3: four quick held as one */
            if (d[i] == PULSE / 2 && (at - c->g0) % TALA_TPA == 0 && m - 4 >= dmin)
                j = i;
        if (j < 0)
            break;
        d[j] = 2 * PULSE;
        for (i = j + 1; i + 3 < m; i++)
            d[i] = d[i + 3];
        m -= 3;
    }
    if (!np)                                      /* (still none: the swaras start afresh, the nearest that can) */
        for (k = 0; k <= hi - lo && !np; k++)
            for (i = -1; i <= 1 && !np; i += 2) {
                int x = prev + i * k;
                if (x < lo || x > hi || x == prev)
                    continue;
                for (q = 0; q < nt && !np; q++) {
                    int8_t w[200];
                    int budget = 2000;
                    raga_reach(g, tg[q], &R);
                    w[0] = (int8_t)x;
                    vntail = mora ? 2 : 0;
                    vtail[0] = (int8_t)k0;
                    vtail[1] = (int8_t)k1;
                    if (raga_can(g, &R, x, m - 1) && (m < 2 || vdfs(c, &R, w, 1, m, tg[q], lo, hi, 1, &budget)))
                        px[np] = (int8_t)x, pt[np++] = tg[q];
                }
            }
    vntail = 0;
    q = np ? rint_(c, 0, np - 1) : -1;
    L[0] = q >= 0 ? px[q] : (nm ? mv[0] : (int8_t)back);
    L[m - 1] = q >= 0 ? pt[q] : (nt ? tg[0] : (int8_t)back);
    for (k = 0; k < np; k++, q = (q + 1) % np) {  /* the whole walk, for the caller to fall back on */
        int budget = 20000;
        raga_reach(g, pt[q], &R);
        L[0] = px[q];
        vntail = mora ? 2 : 0;
        vtail[0] = (int8_t)k0;
        vtail[1] = (int8_t)k1;
        if (vdfs(c, &R, L, 1, m, pt[q], lo, hi, 1, &budget))
            break;
    }
    vntail = 0;
    *pm = m;
    return np;
}

static int vmoves_ok(const comp_t *c, const int8_t *L, int n)   /* every move the vakra raga's */
{
    int i;
    for (i = 1; i < n; i++)
        if (!raga_ok(G(c), L[i - 1], L[i]))
            return 0;
    return 1;
}

static void sing_pl(comp_t *c, const comp_line_t *ln, int upto, int num, int den, int part);

/* a kalpanaswaram round: the theme's opening, then swaras of RLEN[r] half cycles ending at the eduppu */
static void swara_round(comp_t *c, int r)
{
    const raga_t *g = G(c);
    int C = cyc(c), half = C / 2, pal = c->stage == CS_PALLAVI, lo = lowest(g), hi = highest(g);
    int P = pal && r < 2 ? C - c->pl_open : RLEN[r] * half;   /* (the pallavi: to the arudi, the uttarangam's place) */
    if (pal && r < 2 && V(c)) {                   /* (the vakra raga: room to walk from the arudi to its landing) */
        raga_reach_t R0;
        int t0, dmin = RAGA_RMAX + 1;
        for (t0 = lo; t0 <= hi; t0++)
            if (raga_ok(g, t0, c->theme.L[0])) {
                raga_reach(g, t0, &R0);
                dmin = vdist(g, &R0, c->theme.L[c->pl_ar]) < dmin ? vdist(g, &R0, c->theme.L[c->pl_ar]) : dmin;
            }
        if (dmin + 2 > P / PULSE)
            P += C;
    }
    if (pal && r < 2 && P < 6 * PULSE)            /* (too short a place for a walk and its landing: a cycle more) */
        P += C;
    int again = 8, mora = r == 5, A, s, fin, free, m = 0, i, x, prev, tgt, mstart, kp = 3;
    int8_t L[200] = {0}, kph[8] = {0}, vw[200];      /* (136 swaras, 4 quick, the landing, a mora of 3 x 8: < 200) */
    uint8_t d[200];
    uint32_t t;
    own_t own;
    int mine;
    if (c->bare)
        ;
    else if (pal)
        sing_pl(c, &c->theme, r < 2 ? c->pl_open : C, 1, 1, PT_THEME);
    else
        sing(c, &c->theme, r < 2 ? half : C, PT_THEME);
    c->vnote = c->vswara;                          /* (the violin's round: the line the lead's, both; the swaras its) */
    prev = c->nbn ? c->nb[c->nbn - 1].L : 0;
    A = c->theme.L[0] + (chance(c, 50) ? 1 : -1);  /* lands a step from the theme's first swara */
    if (A < lo || A > hi)
        A = 2 * c->theme.L[0] - A;
    if (V(c)) {                                    /* the vakra raga: a swara that moves to the theme's first */
        int8_t pr[RAGA_NMOVES];
        int np = 0;
        for (i = lo; i <= hi; i++)
            if (raga_ok(g, i, c->theme.L[0]))
                pr[np++] = (int8_t)i;
        A = pr[rint_(c, 0, np - 1)];               /* (every note has one: the scales come down and go up) */
        for (i = 0; i < np; i++)
            if ((pr[i] - c->theme.L[0]) * (pr[i] - c->theme.L[0]) < (A - c->theme.L[0]) * (A - c->theme.L[0]) &&
                chance(c, 60))
                A = pr[i];
    }
korvai:
    if (mora) {                                    /* the korvai: 3..5 swaras, as many as leave 6 pulses before it */
        int top = 5;
        while (top > 3 && P - 3 * (top + 1) * PULSE < 6 * PULSE)
            top--;
        kp = rint_(c, 3, top);
        if (V(c))
            kp = vkorvai(c, kph, kp, top, A, lo, hi);
    }
    s = A + kp <= hi ? 1 : -1;                     /* the korvai phrase falls onto A (or rises, near the top) */
    fin = 2 * PULSE;                               /* (the landing swara: an akshara) */
    free = mora ? P - 3 * (kp + 1) * PULSE : P - fin;
    for (t = c->t_at, m = 0; free > 0 && m < 136;) {       /* the swaras' lengths */
        int rel = (int)(t - c->g0);
        if (TL(c)->gati == 4 && rel % TALA_TPA == 0 && free >= TALA_TPA && chance(c, c->form == CF_MAIN || SWARAM_OWN(c) ? SECOND[r] : FAST[r])) {
            for (i = 0; i < 4; i++)
                d[m++] = PULSE / 2;
            t += TALA_TPA;
            free -= TALA_TPA;
        } else if (P >= C && m >= 6 && free >= 2 * PULSE && chance(c, 12)) {
            d[m++] = 2 * PULSE;                    /* a karvai: a breath held */
            t += 2 * PULSE;
            free -= 2 * PULSE;
        } else {
            d[m++] = PULSE;
            t += PULSE;
            free -= PULSE;
        }
    }
    if (V(c)) {
        if (!vround(c, L, d, &m, prev, c->theme.L[0], mora ? kph[0] : RAGA_NONE, mora ? kph[1] : RAGA_NONE, mora, fin, lo, hi) &&
            mora && again--)
            goto korvai;                           /* (no way in range to its first swara: another phrase) */
        tgt = L[m - 1];                            /* (vround leaves the walk's first and last swaras in L) */
        x = L[0];
    } else {
        tgt = mora ? A + kp * s : A;                   /* (in range: s rises only within kp of the top, two octaves up) */
        if (!mora)
            d[m++] = (uint8_t)fin;
        x = prev + (tgt >= prev ? 1 : -1);
        if (!reach(x - tgt, m - 1))
            x = prev + (tgt >= prev ? 2 : -2);
        x = clampi(x, lo, hi);
        if (x == prev)
            x = prev + (prev < hi ? 1 : -1);
        while (!reach(x - tgt, m - 1) && m < 136) {    /* (too far for the swaras: quicker swaras, more of them) */
            int q = 0, half_ = 0;
            for (i = 0; i < m; i++)
                if (d[i] >= 2 * PULSE || (TL(c)->gati == 4 && d[i] == PULSE)) {
                    q = i;
                    half_ = 1;
                    break;
                }
            if (!half_)
                break;
            for (i = m; i > q; i--)
                d[i] = d[i - 1];
            m++;
            d[q] = (uint8_t)(d[q] / 2);
            d[q + 1] = d[q];
        }
    }
    mstart = m;
    if (mora)                                      /* three times, the last landing at the eduppu */
        for (i = 0; i < 3; i++) {
            int j;
            for (j = kp - 1; j >= 0; j--)
                L[m] = (int8_t)(V(c) ? kph[kp - 1 - j] : A + j * s),
                d[m++] = (uint8_t)(j ? PULSE : 2 * PULSE);
        }
    if (V(c))
        for (i = 0; i < mstart; i++)              /* (vround's walk: the fallback) */
            vw[i] = L[i];
    vntail = V(c) && mora ? 2 : 0;                 /* (vakra: the walk kept from a b a b into the korvai) */
    vtail[0] = kph[0];
    vtail[1] = kph[1];
    mine = own_turns(c, &own, lo, hi) && chance(c, 85);   /* (the player's line: most rounds carry a turn of it) */
    for (i = 0; i < 32; i++) {                     /* (a walk cornered by its landing can trill: walk again) */
        if (mine && i < 16 && own_path(c, L, mstart, prev, x, tgt, lo, hi, &own))
            ;
        else if (RLEN[r] < 2 || i >= 24 || !prayoga_path(c, L, mstart, prev, x, tgt, lo, hi, 0))
            swara_path(c, L, mstart, x, tgt, lo, hi);
        if (!trill(L, m) && (!V(c) || vmoves_ok(c, L, mstart)))
            break;
    }
    if (V(c) && i == 32)
        for (i = 0; i < mstart; i++)
            L[i] = vw[i];
    vntail = 0;
    c->un_n = 0;
    for (i = 0, t = c->t_at; i < m; t += d[i], i++) {
        int acc = i >= mstart && (i - mstart) % kp == 0, lst = i >= mstart && (i - mstart) % kp == kp - 1;
        note(c, L[i], d[i], i ? L[i - 1] : RAGA_NONE, i + 1 < m ? L[i + 1] : RAGA_NONE, PT_SWARA, acc ? 112 : 92, acc,
             i == m - 1);
        if (i >= mstart) {                         /* the mridangam with it: dhin on each phrase's first, dhom on its
                                                    * held last, nam and ki between */
            if (i == mstart)
                c->un_lo = t;
            c->un_at[c->un_n] = t;
            c->un_st[c->un_n] = (uint8_t)(acc ? VX_MR_DHIN : lst ? VX_MR_DHOM : (i - mstart) % 2 ? VX_MR_KI : VX_MR_NAM);
            c->un_vel[c->un_n++] = (uint8_t)(acc || lst ? 112 : 88);
            c->un_hi = t + 1;                      /* (to its last stroke: the theka takes the samam after) */
        }
    }
}

/* ------------------------------------------------------------------ the pallavi --- */
/* ---- the main piece's kalpanaswaram closes as in a concert [docs/CONCERT.md: Field 2018; Nelson 2011]: the koraippu, turns
 * of a cycle (two, in the short talas), then half, half again..., the lead and the violin landing on one swara; swaras
 * flowing; the korvai, large: a phrase losing its first swara each time (gopucca), then a mora, all of it three times. */
static int vkorvai(comp_t *c, int8_t *ph, int kp, int top, int A, int lo, int hi);
static int turn_from(comp_t *c, int prev, int A, int m, int lo, int hi)   /* a swara a move from prev, m - 1 moves from A */
{
    int8_t mv[RAGA_NMOVES], ok[RAGA_NMOVES];
    int k, n = 0, nm = 0;
    raga_reach_t R;
    if (V(c)) {
        raga_reach(G(c), A, &R);
        nm = vmoves(c, prev, lo, hi, mv);
    } else
        for (k = -2; k <= 2; k++)
            if (k && prev + k >= lo && prev + k <= hi)
                mv[nm++] = (int8_t)(prev + k);
    for (k = 0; k < nm; k++)
        if (V(c) ? raga_can(G(c), &R, mv[k], m - 1) : reach(A - mv[k], m - 1))
            ok[n++] = mv[k];
    return n ? ok[rint_(c, 0, n - 1)] : RAGA_NONE;
}
static int turn_path(comp_t *c, int8_t *L, int m, int prev, int A, int lo, int hi, const own_t *own)   /* 0: no way there */
{
    int i, x;
    for (i = 0; i < 24; i++) {
        if ((x = turn_from(c, prev, A, m, lo, hi)) == RAGA_NONE)
            return 0;
        if (!(own && i < 12 && m >= 6 && own_path(c, L, m, prev, x, A, lo, hi, own)))
            swara_path(c, L, m, x, A, lo, hi);
        if (!trill(L, m) && (!V(c) || vmoves_ok(c, L, m)))
            return 1;
    }
    return !V(c);
}
static int landing(comp_t *c, int lo, int hi)     /* the turns' last swara: one that moves on to the line's first, a nyasa
                                                   * where it can be */
{
    int L, T = c->theme.L[0], best = T, bs = 99;
    for (L = lo; L <= hi; L++)
        if (V(c) ? raga_ok(G(c), L, T) : L != T && L - T <= 2 && T - L <= 2) {
            int s = (L > T ? L - T : T - L) + (raga_is_nyasa(G(c), L) ? 0 : 4);
            if (s < bs)
                bs = s, best = L;
        }
    return best;
}
static int turn_len(const comp_t *c, int step)    /* a turn of the koraippu, in half aksharas; 0 past the last */
{
    int S = TL(c)->aksharas * (TL(c)->aksharas < 8 ? 4 : 2);
    for (; step > 0; step--) {
        if (S % 2 || S < 4)
            return 0;
        S /= 2;
    }
    return S;
}
static int turn_count(comp_t *c, int len, int prev, int A, int lo, int hi)   /* swaras in a turn of len: any the raga can
                                                   * come back to A in; 0: none */
{
    int left = len - (len >= 4 ? 2 : 1), top = TL(c)->gati == 4 ? 2 * left + 1 : left + 1, m, n = 0, pick = 0;
    uint32_t keep = c->rng;
    for (m = left + 1; m <= top && m <= 130; m++)
        if (turn_from(c, prev, A, m, lo, hi) != RAGA_NONE) {
            n++;
            c->rng = c->rng * 1664525u + 1013904223u;
            if ((c->rng >> 8) % (uint32_t)n == 0 || m <= left + 1 + left / 2)
                pick = m;
        }
    c->rng = keep;
    rnd(c);
    return pick;
}
static void koraippu(comp_t *c, int step)
{
    int len = turn_len(c, step), lo = lowest(G(c)), hi = highest(G(c)), E = landing(c, lo, hi), C2 = cyc(c) / PULSE, r, w, k;
    int prev = c->nbn ? c->nb[c->nbn - 1].L : c->theme.L[c->theme.n - 1], m = 0, i, ok = 0;
    if (step)                                     /* (from the swara the turns before landed on) */
        prev = E;
    int8_t L[136];
    uint8_t d[136];
    own_t own;
    int mine = own_turns(c, &own, lo, hi);
    for (r = 1; 2 * len * r % C2; r++)
        ;
    for (k = 0; k < r; k++)
        for (w = 0; w < 2; w++) {
            uint32_t keep = c->rng;
            int violin = w && c->acc;
            if (violin)
                c->rng = c->vrng;
            if (!(w && len <= C2 / 4 && ok && prev == E)) {   /* (the short turns: the answer is the phrase itself) */
                int left = len - (len >= 4 ? 2 : 1), n = turn_count(c, len, prev, E, lo, hi), two = n - 1 - left;
                for (m = 0; n && left > 0; left--)
                    if (two > 0 && rint_(c, 1, left) <= two)   /* (this half akshara: two swaras) */
                        d[m++] = PULSE / 2, d[m++] = PULSE / 2, two--;
                    else
                        d[m++] = PULSE;
                d[m++] = (uint8_t)((len >= 4 ? 2 : 1) * PULSE);
                ok = n && turn_path(c, L, m, prev, E, lo, hi, mine ? &own : 0);
                if (!ok)                          /* (no way there in so few: the swara itself, held) */
                    L[0] = (int8_t)E, d[0] = (uint8_t)(len * PULSE > 240 ? 240 : len * PULSE), m = 1;
            }
            c->vnote = (uint8_t)violin;
            for (i = 0; i < m; i++)
                note(c, L[i], d[i], i ? L[i - 1] : RAGA_NONE, i + 1 < m ? L[i + 1] : RAGA_NONE, PT_SWARA, w ? 88 : 94, 0, i == m - 1);
            c->vnote = 0;
            if (m == 1)
                c->t_at += (uint32_t)(len * PULSE - d[0]);
            prev = E;
            if (violin)
                c->vrng = c->rng, c->rng = keep;
        }
}

static void grand_korvai(comp_t *c)
{
    const raga_t *g = G(c);
    int lo = lowest(g), hi = highest(g), u = TL(c)->gati == 4 ? PULSE / 2 : PULSE, C = cyc(c), A = landing(c, lo, hi);
    int8_t S[6][5], L[150], ph[8] = {0};
    uint8_t d[150];
    int n[6], each[6], ns, t, i, j, k, r, m, free, total = 0, prev, y = RAGA_NONE, un = 0;
    if (!V(c) && A + 5 <= hi && chance(c, 50)) {  /* the swaras fewer each time: up five to the top, four of them, three;
                                                   * the mora falls from there onto A */
        for (ns = 6, j = 0; j < 6; j++)
            for (n[j] = j < 3 ? 5 - j : 4, each[j] = 1, i = 0; i < n[j]; i++)
                S[j][i] = (int8_t)(j < 3 ? A + 1 + j + i : A + 8 - j - i);
    } else {                                      /* the rests fewer: one phrase with two after each swara, one, none (the
                                                   * mora's first) [Shrinivas's korvai in Todi: Field 2018, ex. 3] */
        if (V(c))
            k = vkorvai(c, ph, 4, 4, A, lo, hi);
        else
            for (k = 4, i = 0; i < 4; i++)
                ph[i] = (int8_t)(A + 3 <= hi ? A + 3 - i : A - 3 + i);
        for (ns = 5, j = 0; j < 5; j++)
            for (n[j] = k, each[j] = j < 2 ? 3 - j : 1, i = 0; i < k; i++)
                S[j][i] = ph[i];
    }
    for (j = 0; j < ns; j++)
        total += n[j] * each[j] + (each[j] == 1);
    total = (3 * total + 4) * u;
    sing(c, &c->theme, C, PT_THEME);
    prev = c->nbn ? c->nb[c->nbn - 1].L : 0;
    free = (total + 4 * PULSE + C - 1) / C * C - total;
    for (m = 0, i = free; i > 0; m++) {
        d[m] = (uint8_t)(i % PULSE ? i % PULSE : PULSE);
        i -= d[m];
    }
    for (t = 0; t < 40 && y == RAGA_NONE; t++) {  /* swaras to one that moves on to the phrase's first */
        k = rint_(c, lo, hi);
        if ((V(c) ? raga_ok(g, k, S[0][0]) : k != S[0][0] && k - S[0][0] <= 2 && S[0][0] - k <= 2) &&
            turn_from(c, prev, k, m, lo, hi) != RAGA_NONE)
            y = k;
    }
    if (y == RAGA_NONE || !turn_path(c, L, m, prev, y, lo, hi, 0))
        L[0] = c->theme.L[0], d[0] = (uint8_t)free, m = 1;
    for (i = 0; i < m; i++)
        note(c, L[i], d[i], i ? L[i - 1] : RAGA_NONE, i + 1 < m ? L[i + 1] : S[0][0], PT_SWARA, 92, 0, 0);
    c->un_lo = c->t_at;
    for (r = 0; r < 3; r++)
        for (j = 0; j < ns; j++)
            for (i = 0; i < n[j]; i++) {
                int last = i == n[j] - 1, D = (each[j] + (last && each[j] == 1) + (last && j == ns - 1 && r < 2 ? 2 : 0)) * u;
                if (un < COMP_UN && (!i || last || each[j] == 3)) {   /* (the mridangam with it) */
                    c->un_at[un] = c->t_at;
                    c->un_st[un] = (uint8_t)(last ? VX_MR_DHOM : i ? VX_MR_NAM : VX_MR_DHIN);
                    c->un_vel[un++] = (uint8_t)(100 + 6 * r);
                }
                note(c, S[j][i], D, i ? S[j][i - 1] : RAGA_NONE, last ? RAGA_NONE : S[j][i + 1], PT_KORVAI, i ? 96 : 112, !i, last);
            }
    c->un_n = un;
    c->un_hi = c->t_at;
}

static int pl_move(const comp_t *c, int a, int b)   /* the raga's move: vakra, as its scales; else a step or a skip */
{
    return V(c) ? raga_ok(G(c), a, b) : a != b && a - b <= 2 && b - a <= 2;
}

static int pl_can(comp_t *c, int x, int A, int m)   /* m swaras can walk from x to A (in the whole range) */
{
    raga_reach_t R;
    if (!V(c))
        return reach(A - x, m - 1);
    raga_reach(G(c), A, &R);
    return raga_can(G(c), &R, x, m - 1);
}

/* m swaras from x to A in lo..hi, every move the raga's; 0 when there is no such walk */
static int pl_path(comp_t *c, int8_t *out, int m, int x, int A, int lo, int hi)
{
    int j;
    if (m < 2 || m > VD_MAX)
        return 0;
    if (V(c)) {
        raga_reach_t R;
        int budget = 3000;
        raga_reach(G(c), A, &R);
        out[0] = (int8_t)x;
        if (!raga_can(G(c), &R, x, m - 1) || !vdfs(c, &R, out, 1, m, A, lo, hi, A >= x ? 1 : -1, &budget))
            return 0;
    } else {
        if (!reach(A - x, m - 1))
            return 0;
        swara_path(c, out, m, x, A, lo, hi);
    }
    for (j = 1; j < m; j++)
        if (out[j] < lo || out[j] > hi || !pl_move(c, out[j - 1], out[j]))
            return 0;
    return out[0] == x && out[m - 1] == A;
}

/* n swaras' lengths (half aksharas) filling u: each at least one; the last held up to `last` more; the rest to swaras
 * that bear dwelling (nyasa, jiva: up to 4), the others up to 2 */
static void pl_times(comp_t *c, const int8_t *L, uint8_t *d, int n, int u, int last)
{
    const raga_t *g = G(c);
    int i, slack = u - n, guard;
    for (i = 0; i < n; i++)                       /* each at least one */
        d[i] = 1;
    if (last && slack > 0) {
        i = slack < last ? slack : rint_(c, 1, last);
        d[n - 1] = (uint8_t)(d[n - 1] + i);
        slack -= i;
    }
    for (guard = 0; slack > 0 && guard < 200; guard++) {
        i = rint_(c, 0, n - 1);
        if (d[i] < (raga_is_nyasa(g, L[i]) || raga_is_jiva(g, L[i]) ? 4 : 2)) {
            d[i]++;
            slack--;
        }
    }
    d[n - 1] = (uint8_t)(d[n - 1] + slack);
}

static int pl_trill(const int8_t *a, int na, const int8_t *b, int nb)   /* a b a b in a then b (a join) */
{
    int8_t w[2 * COMP_LINE];
    int i;
    for (i = 0; i < na; i++)
        w[i] = a[i];
    for (i = 0; i < nb; i++)
        w[na + i] = b[i];
    return trill(w, na + nb);
}

static int pl_rep3(const int8_t *w, int n)   /* a group of three sung twice running (s g r s g r): a weak line */
{
    int k;
    for (k = 0; k + 5 < n; k++)
        if (w[k] == w[k + 3] && w[k + 1] == w[k + 4] && w[k + 2] == w[k + 5])
            return 1;
    return 0;
}

static int make_niraval(comp_t *c, int k);

/* the line: from the eduppu, the purvangam rising to the arudi (a nyasa of the middle octave, the jiva's most), held 1
 * to 2 aksharas from the start of the second anga; the uttarangam from a move off it to a swara that moves on to the
 * line's first, so the line comes round again */
static void make_pallavi(comp_t *c)
{
    const raga_t *g = G(c);
    int n = g->n, lo = clampi(-3, lowest(g), 0), hi = clampi(n + 2, n, highest(g)), C = cyc(c);
    int pu = (TL(c)->anga[0] * TALA_TPA - c->eduppu) / PULSE, tot = C / PULSE, tries, i, fb_ar = -1, fb_open = 0, fb_k = -1;
    comp_line_t *ln = &c->theme;
    static comp_line_t fb, fbn[3];                /* (static: not on the small stack) */
    for (tries = 0; tries < (fb_ar < 0 ? 3000 : 1500); tries++) {   /* (past 1500 with no line at all: it opens on any swara) */
        int8_t P[COMP_LINE], U[COMP_LINE], ny[16], E[VD_MAX], Y[VD_MAX], w[COMP_LINE];   /* (E, Y: swaras of lo..hi) */
        uint8_t dp[COMP_LINE], du[COMP_LINE];
        int hu = rint_(c, 2, tot - pu - 3 < 4 ? tot - pu - 3 : 4), uu = tot - pu - hu;
        int ar, x0, mp, mu, k, nk = 0, ne = 0, nyy = 0, L, m;
        for (L = 1; L <= n && nk < 16; L++)
            if (raga_is_nyasa(g, L))
                ny[nk++] = (int8_t)L;
        ar = ny[rint_(c, 0, nk - 1)];             /* (tara Sa always is one) */
        for (k = 0; k < nk; k++)                  /* the upper tetrachord's most: the purvangam climbs to it */
            if ((raga_is_jiva(g, ny[k]) && chance(c, 40)) || (2 * ny[k] >= n && chance(c, 35)))
                ar = ny[k];
        x0 = tries < 1500 ? nyasa_below(g, rint_(c, 0, ar - 1)) : rint_(c, 0, n);
        mp = rint_(c, (pu + 1) / 2, pu);
        if (!pl_path(c, P, mp + 1, x0, ar, lo, hi))
            continue;
        for (L = lo; L <= n; L++)                 /* the uttarangam's last: a swara that moves on to the first */
            if (L != x0 && pl_move(c, L, x0) && (L <= ar || chance(c, 30)))
                E[ne++] = (int8_t)L;
        for (L = lo; L <= hi; L++)
            if (pl_move(c, ar, L))
                Y[nyy++] = (int8_t)L;
        if (!ne || !nyy)
            continue;
        mu = rint_(c, (uu + 1) / 2 > 2 ? (uu + 1) / 2 : 2, uu);
        if (!pl_path(c, U, mu, Y[rint_(c, 0, nyy - 1)], E[rint_(c, 0, ne - 1)], lo, hi))
            continue;
        for (m = 0; m < mp; m++)
            w[m] = P[m];
        w[m++] = (int8_t)ar;
        for (k = 0; k < mu; k++)
            w[m++] = U[k];
        if (pl_trill(w, m, w, m) || pl_rep3(w, m))   /* (no a b a b, round the join too; no group sung twice) */
            continue;
        pl_times(c, P, dp, mp, pu, 0);
        pl_times(c, U, du, mu, uu, 2);
        for (i = 0; i < m; i++) {                 /* the line: its swaras and their lengths */
            ln->L[i] = w[i];
            ln->d[i] = (uint8_t)((i < mp ? dp[i] : i == mp ? hu : du[i - mp - 1]) * PULSE);
        }
        ln->n = m;
        c->pl_ar = mp;
        c->pl_open = (pu + hu) * PULSE;
        k = make_niraval(c, 1);
        if (!k && fb_ar >= 0)                     /* (no niraval of it, and a fallback kept: the next line) */
            continue;
        {                                         /* (k: how many from the first are good; all three made) */
            int k2 = make_niraval(c, 2), k3 = make_niraval(c, 3);
            k = k ? (k2 ? (k3 ? 3 : 2) : 1) : 0;
        }
        c->pl_nn = k ? k : 3;
        if (k == 3)
            return;                               /* (a line the niravals sing anew: the raga allows other walks of its
                                                   * rhythm) */
        if (k > fb_k) {                           /* (else the line with the most good niravals is kept, those after
                                                   * them left out: where the raga's walks allow no more unlike them) */
            fb_k = k;
            fb = *ln, fb_ar = mp, fb_open = c->pl_open;
            fbn[0] = c->nir[0], fbn[1] = c->nir[1], fbn[2] = c->nir[2];
        }
    }
    if (fb_ar >= 0) {
        *ln = fb;
        c->pl_ar = fb_ar, c->pl_open = fb_open, c->pl_nn = fb_k > 0 ? fb_k : 3;
        c->nir[0] = fbn[0], c->nir[1] = fbn[1], c->nir[2] = fbn[2];
        return;
    }
    ln->n = 0;                                    /* (never: measured; a scale walk, so the stage still plays) */
    for (i = 0; i < tot && ln->n < COMP_LINE; i++) {
        ln->L[ln->n] = (int8_t)(i < pu ? i % 2 : 1 + i % 2);
        ln->d[ln->n++] = PULSE;
    }
    c->pl_ar = pu;
    c->pl_open = (pu + 1) * PULSE;
    c->pl_nn = 3;
    c->nir[0] = c->nir[1] = c->nir[2] = *ln;
}

/* niraval k (1..3): the line's rhythm and arudi kept, new swaras before and after it: the first one the statement
 * before moves on to, the last one that moves on to the line's first (so every statement joins); the range
 * opening upward with k (the third to tara Pa); of a few tries the one with the most new swaras; the third, of
 * those with a third or more new, the one reaching highest */
static int make_niraval(comp_t *c, int k)   /* 1: a third or more of the swaras new (one, for a short line), and
                                             * unlike the niravals before it */
{
    const raga_t *g = G(c);
    const comp_line_t *ln = &c->theme;
    int n = g->n, lo = lowest(g), top = k == 3 ? highest(g) : clampi(n + k, n, highest(g));
    int a = c->pl_ar, N = ln->n;   /* (down to mandra Pa; the third up to tara Pa) */
    int tries, best = -1, bpk = 0, pos = N - 3, bkey = -1;
    comp_line_t before = k == 1 ? *ln : c->nir[k - 2], *out = &c->nir[k - 1];
    c->pl_last = before.L[N - 1];
    *out = *ln;
    int8_t X[VD_MAX], YE[64][2];                 /* (X: swaras of lo..top; YE: pairs) */
    int nx = 0, nye = 0, mu = N - a - 1, L, y;
    for (L = lo; L <= top; L++)                   /* the first: one the statement before moves on to, and that can walk
                                                   * to the arudi in time */
        if (L != ln->L[a] && pl_move(c, c->pl_last, L) && (a == 1 ? pl_move(c, L, ln->L[a]) : pl_can(c, L, ln->L[a], a + 1)))
            X[nx++] = (int8_t)L;
    for (y = lo; y <= top && mu >= 2; y++)        /* the uttarangam: from a move off the arudi to one that moves on to
                                                   * the line's first, in time */
        if (pl_move(c, ln->L[a], y))
            for (L = lo; L <= top && nye < 64; L++)
                if (pl_move(c, L, ln->L[0]) && pl_can(c, y, L, mu))
                    YE[nye][0] = (int8_t)y, YE[nye][1] = (int8_t)L, nye++;
    for (tries = 0; tries < (V(c) ? 96 : 32) && nx && (mu < 2 || nye); tries++) {
        comp_line_t t = *ln;
        int8_t w[COMP_LINE];
        int diff = 0, pk = -99, i, q;
        t.L[0] = X[rint_(c, 0, nx - 1)];
        if (a >= 2 && !pl_path(c, w, a + 1, t.L[0], ln->L[a], lo, top))
            continue;
        for (i = 1; i < a; i++)
            t.L[i] = w[i];
        if (mu >= 2) {
            q = rint_(c, 0, nye - 1);
            if (!pl_path(c, w, mu, YE[q][0], YE[q][1], lo, top))
                continue;
            for (i = 0; i < mu; i++)
                t.L[a + 1 + i] = w[i];
        }
        if (mu == 1 && !pl_move(c, t.L[N - 1], ln->L[0]))
            continue;
        i = N < 3 ? N : 3;                        /* (the joins only: a kriti's own line may have an a b a b in it) */
        if (pl_trill(before.L + N - i, i, t.L, N) || pl_trill(t.L, N, ln->L, i) || pl_trill(t.L, N, t.L, N))
            continue;
        {
            int fresh = 1, key, j;
            for (i = 0; i < N; i++) {
                diff += i && i != a && i != N - 1 && t.L[i] != ln->L[i];
                pk = t.L[i] > pk ? t.L[i] : pk;
            }
            for (j = 0; j < k - 1; j++) {         /* (unlike each niraval before it, in some swara) */
                for (i = 0; i < N && t.L[i] == c->nir[j].L[i]; i++)
                    ;
                fresh &= i < N;
            }
            key = 2 * (pos >= 3 ? 3 * diff >= pos : diff >= (pos > 0)) + fresh;
            if (key > bkey || (key == bkey && (k == 3 && key >= 2 ? pk > bpk
                                                                  : diff > best || (diff == best && (k == 3 ? pk > bpk : pk < bpk))))) {
                bkey = key, best = diff, bpk = pk;
                *out = t;
            }
        }
    }
    return bkey == 3;
}

/* the ragamalika swaras (docs/RAGAMALIKA_RESEARCH.md): the ragas joined twice or more in the fifty pallavis found, whose
 * phrases are set by hand, those joined most named twice; the last one from those that ended them, by how often */
static const uint8_t RGM_MID[] = {3, 3, 20, 20, 22, 22, 24, 24, 32, 32, 35, 35,   /* Hindolam, Sahana, Hamsanandi, Valaji, Ranjani, Kanada, */
    0, 1, 12, 15, 25, 27, 30, 31, 33, 34, 37, 38, 40, 41, 43, 73, 76, 83, 87, 96, 117};   /* Hamsadhwani, Mohanam, Mayamalavagowla,
    * Shanmukhapriya, Dhanyasi, Vasantha, Nalinakanthi, Kalyanavasantham, Kuntalavarali, Bowli, Madhuvanti, Bageshri, Atana, Bahudari,
    * Bilahari, Mohanakalyani, Nattaikurinji, Sama, Simhendramadhyamam, Varali, Hamir Kalyani */
static const uint8_t RGM_LAST[] = {113, 113, 113, 21, 21, 28, 93, 114};   /* Behag, Sivaranjani, Malayamarutham, Surutti, Brindavana Saranga */
static int semis(const raga_t *g, int L) { return 12 * raga_octave(g, L) + g->sthana[raga_note(g, L)]; }

/* the pallavi's line in another raga: its rhythm, eduppu and arudi, by the walk that raga has nearest the line's own pitches
 * (the arudi a nyasa, the last swara one that moves on to the first) */
static int line_in(comp_t *c, const raga_t *from, const comp_line_t *ln, comp_line_t *out)
{
    int16_t cost[2][4 * RAGA_MAXN + 1];           /* (this swara's and the one before's) */
    static int8_t back[COMP_LINE][4 * RAGA_MAXN + 1] SCORE_POOL;
    const raga_t *g = G(c);
    int lo = lowest(g), hi = highest(g), N = ln->n, W = hi - lo + 1, x0, i, a, b, best = 32000, tries;
    for (tries = 0; tries < 12 && best == 32000; tries++)   /* (an a b a b in the nearest: a little off it) */
        for (x0 = lo; x0 <= hi; x0++) {
            int8_t w[COMP_LINE];
            int end = -1, d0 = semis(g, x0) - semis(from, ln->L[0]);
            if (d0 > 4 || d0 < -4)
                continue;
            for (i = 0; i < N; i++)
                for (b = 0; b < W; b++) {
                    int d = semis(g, lo + b) - semis(from, ln->L[i]), m = 32000;
                    cost[i & 1][b] = 32000;
                    if (i ? (i == c->pl_ar && !raga_is_nyasa(g, lo + b)) : lo + b != x0)
                        continue;
                    for (a = 0; i && a < W; a++)
                        if (cost[~i & 1][a] < m && pl_move(c, lo + a, lo + b))
                            m = cost[~i & 1][a], back[i][b] = (int8_t)a;
                    if (i && m == 32000)
                        continue;
                    m = (i ? m : 0) + (d < 0 ? -d : d) * (ln->d[i] / PULSE + (i == c->pl_ar)) + (tries ? rint_(c, 0, 2 * tries) : 0);
                    cost[i & 1][b] = (int16_t)(m > 31000 ? 31000 : m);
                }
            for (b = 0; b < W; b++)
                if (cost[~N & 1][b] < best && pl_move(c, lo + b, x0) && (end < 0 || cost[~N & 1][b] < cost[~N & 1][end]))
                    end = b;
            if (end < 0)
                continue;
            for (a = end, i = N - 1; i >= 0; a = back[i][a], i--)
                w[i] = (int8_t)(lo + a);
            if (pl_trill(w, N, w, N))
                continue;
            best = cost[~N & 1][end];
            *out = *ln;
            for (i = 0; i < N; i++)
                out->L[i] = w[i];
        }
    return best < 32000;
}

static void rgm_choose(comp_t *c)         /* three, each unlike its neighbours, none in this concert */
{
    int k, need, i, j, again = 4;
    c->rgm[0] = (uint8_t)c->cfg.raga;
    c->sang = c->theme;
    for (k = 1; k <= COMP_RGM; k++) {
        const uint8_t *from = k < COMP_RGM ? RGM_MID : RGM_LAST;
        int n = k < COMP_RGM ? (int)sizeof RGM_MID : (int)sizeof RGM_LAST, done = 0;
        for (need = 4; !done; need--) {   /* (four apart, as most neighbours in the concerts found; else three...) */
            uint8_t cand[sizeof RGM_MID];
            int nc = 0;
            if (need == 1 && k == COMP_RGM && again-- > 0) {   /* (no last one fits: another before it) */
                k -= 2;
                break;
            }
            for (i = 0; i < n; i++) {
                int r = from[i], ok = comp_unlike(c->rgm[k - 1], r) >= need;
                for (j = 0; j < c->nset && need > 1; j++)
                    ok &= c->set[j].raga != r;
                for (j = 0; j < k; j++)
                    ok &= c->rgm[j] != r;
                if (k == COMP_RGM - 1) {  /* (and a last one is left that is unlike it) */
                    int left = 0;
                    for (j = 0; j < (int)sizeof RGM_LAST; j++) {
                        int q = RGM_LAST[j], one = q != r && q != c->rgm[0] && q != c->rgm[1] && comp_unlike(r, q) >= (need > 3 ? 3 : need), m;
                        for (m = 0; m < c->nset && need > 1; m++)
                            one &= c->set[m].raga != q;
                        left |= one;
                    }
                    ok &= left;
                }
                if (ok)
                    cand[nc++] = (uint8_t)r;
            }
            while (nc && !done) {         /* of these, one whose line can be sung */
                int at = rint_(c, 0, nc - 1);
                c->cfg.raga = c->rgm[k] = cand[at];
                done = line_in(c, raga_get(c->rgm[0]), &c->sang, &c->nir[k - 1]);
                cand[at] = cand[--nc];
            }
        }
    }
    c->cfg.raga = c->rgm[0];
}

static void raga_to(comp_t *c, int k)     /* from here in the ragamalika's raga k (0: the main one), the line in it */
{
    comp_ev_t e = {0};
    const raga_t *was = G(c);
    int s = semis(was, c->nbn ? c->nb[c->nbn - 1].L : c->theme.L[c->theme.n - 1]);
    c->cfg.raga = c->rgm[k];
    c->theme = k ? c->nir[k - 1] : c->sang;
    e.at = c->t_at, e.dur = 1, e.kind = EV_RAGA, e.stage = (uint8_t)c->ist, e.part = PT_SWARA, e.section = (uint8_t)c->item;
    e.L = (int8_t)clampi(raga_snap(G(c), s), lowest(G(c)), highest(G(c)));   /* (where the voice is: the swaras go on from there) */
    e.vel = c->rgm[k], e.prev = e.next = RAGA_NONE, e.piece = c->piece;
    nb_add(c, &e);
}

static void item(comp_t *c, int k, int arg, int stage);
static void ragamalika(comp_t *c, int stage)   /* in each: swaras straight off, the violin's on the line, a longer round, its answer,
                                                * the line; then back through them, a round each, to the main raga */
{
    int k, brief = cyc(c) < 8 * TALA_TPA ? 4 : 2, more = cyc(c) > 12 * TALA_TPA ? 2 : 4;   /* (a cycle, then two; in the
                                                   * short talas two and two, in the longest one and one) */
    for (k = 1; k <= COMP_RGM; k++) {
        item(c, IT_RAGA, k > 1 ? k : COMP_RGM + 1, stage);
        item(c, IT_BARE, brief, stage);
        if (c->acc)
            item(c, IT_SWARA, brief | COMP_IT_VIOLIN, stage);
        item(c, IT_SWARA, more, stage);
        if (c->acc)
            item(c, IT_SWARA, more | COMP_IT_VIOLIN, stage);
        item(c, IT_THEME, 0, stage);
    }
    for (k = COMP_RGM - 1; k >= 0; k--) {
        item(c, IT_RAGA, k, stage);
        item(c, IT_BARE, brief, stage);
    }
}

/* the main piece's niraval (a concert): the kriti's line, its arudi the rest where its first cycle ends; how many good
 * statements there are, 0: none (the line has no such rest, or the raga no other walks of its rhythm) */
static int kriti_niraval(comp_t *c)
{
    const comp_line_t *ln = &c->theme;
    int i, at = 0, k = 0;
    for (i = 0; i < ln->n && at < cyc(c); i++)
        at += ln->d[i];
    if (at != cyc(c) || i < 3 || i > ln->n - 2)
        return 0;
    c->pl_ar = i - 1;
    while (k < 3 && make_niraval(c, k + 1))
        k++;
    return k;
}

/* a statement of the line (or its opening, `upto` ticks) at num/den of its lengths: its first swara and arudi
 * accented */
static void sing_pl(comp_t *c, const comp_line_t *ln, int upto, int num, int den, int part)
{
    int i, acc = 0, m = 0;
    while (m < ln->n && acc < upto)
        acc += ln->d[m++];
    for (i = 0; i < m; i++) {
        int a = i == 0 || i == c->pl_ar;
        note(c, ln->L[i], ln->d[i] * num / den, i ? ln->L[i - 1] : RAGA_NONE, i + 1 < m ? ln->L[i + 1] : RAGA_NONE, part,
             a ? 112 : 96, a, i == m - 1);
    }
}

/* the mridangam marks each statement's eduppu (tham) and arudi (dhin), at least as strong as the cycle's strongest */
static int pl_accents(comp_t *c, stroke_t *s, int m, uint32_t at, uint32_t endc)
{
    int k, i, j, vmax = 112;
    for (i = 0; i < m; i++)
        vmax = s[i].vel > vmax ? s[i].vel : vmax;
    for (k = 0; k < c->nbn && c->nb[k].at < endc; k++) {
        const comp_ev_t *e = &c->nb[k];
        int tick = (int)(e->at - at), st = e->prev == RAGA_NONE ? VX_MR_THAM : VX_MR_DHIN;
        if (e->at < at || e->stage != CS_PALLAVI || !e->accent ||
            (e->part != PT_THEME && e->part != PT_NIRAVAL && e->part != PT_CLOSE))
            continue;
        for (i = 0; i < m && s[i].tick < tick; i++)
            ;
        if (i < m && s[i].tick == tick) {
            s[i].stroke = (uint8_t)st;
            s[i].vel = (uint8_t)vmax;
        } else if (m < 64) {
            for (j = m++; j > i; j--)
                s[j] = s[j - 1];
            s[i].tick = (uint16_t)tick, s[i].stroke = (uint8_t)st, s[i].vel = (uint8_t)vmax;
        }
    }
    return m;
}

/* the varnam's cycle: the score's row as written (repertoire.h). A raga has at most one varnam in a tala. */
static const piece_t *varnam_of(int raga, int tala)
{
    int i;
    for (i = 0; i < PIECES; i++)
        if (pieces[i].id == raga && pieces[i].varnam && pieces[i].tala == tala)
            return &pieces[i];
    return 0;
}
static const char *varnam_score(const comp_t *c, int row) { return varnam_of(c->cfg.raga, c->cfg.tala)->rows[row].score; }
static void varnam_row(comp_t *c, const char *s, int fast)   /* fast: the second speed, a row in half a cycle */
{
    comp_line_t w;
    verse_line_t v;
    int i, n0 = c->nbn, all = verse_line(s, &v), num = fast ? 3 : 6;   /* (half ticks in two eighths) */
    uint32_t t0 = c->t_at;
    for (i = w.n = 0; i < v.n; i++)               /* (in the second speed the swaras between, already twice as fast, are
                                                   * left out: too quick to sing) */
        if (!fast || !(v.at[i] & 1))
            v.l[w.n] = v.l[i], v.at[w.n++] = v.at[i];
    v.at[w.n] = (uint8_t)all;
    for (i = 0; i < w.n; i++)
        w.L[i] = v.l[i], w.d[i] = (uint8_t)(v.at[i + 1] * 3 / 2 - v.at[i] * 3 / 2);
    c->t_at += v.at[0] * 3u / 2;                  /* (a rest at the start) */
    sing(c, &w, 0x7FFF, PT_THEME);
    for (i = n0; i < c->nbn; i++) {               /* every time to half a tick */
        int at = v.at[i - n0] * num / 2, d = v.at[i - n0 + 1] * num / 2 - at;
        c->nb[i].at = t0 + (uint32_t)(at / 2);
        c->nb[i].dur = (uint16_t)(d / 2);
        c->nb[i].half = (uint8_t)((at & 1) | (d & 1) << 1 | (fast ? 4 : 0));
        if (piece_anya(c->cfg.raga, c->nb[i].prev, c->nb[i].L, c->nb[i].next))
            c->nb[i].anya = RAGA_AS;
    }
    c->t_at = t0 + (uint32_t)(all * num / 4);
}

static void build_item(comp_t *c)
{
    int k = c->it[c->item], a = c->iarg[c->item] & ~COMP_IT_VIOLIN, C = cyc(c);
    c->ist = c->istage[c->item];
    if (c->iarg[c->item] & COMP_IT_VIOLIN) {           /* the violin's turn: a swara round as long as the lead's, landing
                                                   * where it lands; or the lead's niraval stated again [VIOLIN_RESEARCH] */
        if (c->acc) {
            uint32_t r = c->rng;
            c->rng = c->vrng;
            if (k == IT_SWARA) {
                c->dens = a < 4 ? 1 : 2;
                c->vswara = 1;
                swara_round(c, a);
                c->vswara = 0;
            } else {
                c->dens = 1;
                c->vnote = 1;
                sing_pl(c, &c->nir[a - 1], 0x7FFF, 1, 1, PT_NIRAVAL);
            }
            c->vnote = 0;
            c->vrng = c->rng, c->rng = r;
        }
        c->item++;
        return;
    }
    switch (k) {
    case IT_THEME:
        c->dens = 0;
        if (c->stage == CS_PALLAVI)
            sing_pl(c, &c->theme, 0x7FFF, 1, 1, PT_THEME);
        else
            sing(c, &c->theme, 0x7FFF, PT_THEME);
        break;
    case IT_NIRAVAL:
        c->dens = 1;
        if (a == 4) {                             /* (the main piece's second speed: the last statement, its long swaras
                                                   * sung as two) */
            if (c->sang_k != 4) {
                int i;
                c->sang = c->nir[c->pl_nn - 1], c->sang_k = 4;
                for (i = 0; i < 16 && split(c, &c->sang, 0); i++)
                    ;
                for (i = 0; i < 6 && TL(c)->gati == 4 && split(c, &c->sang, 1); i++)
                    ;
            }
            sing(c, &c->sang, 0x7FFF, PT_NIRAVAL);
            break;
        }
        sing_pl(c, &c->nir[a - 1], 0x7FFF, 1, 1, PT_NIRAVAL);
        break;
    case IT_TRIK: {                               /* half speed, as composed, double, tisra */
        static const uint8_t num[4] = {2, 1, 1, 2}, den[4] = {1, 1, 2, 3};
        c->dens = a == 0 ? 0 : a == 2 ? 2 : 1;
        sing_pl(c, &c->theme, 0x7FFF, num[a], den[a], PT_TRIKALAM);
        break;
    }
    case IT_SANG:
        c->dens = 1;
        if (a != c->sang_k)
            make_sangati(c, a);
        sing(c, &c->sang, 0x7FFF, PT_SANGATI);
        break;
    case IT_SWARA:
        c->dens = a < 4 ? 1 : 2;
        swara_round(c, a);
        break;
    case IT_KORVAI:                               /* the tani from the next samam: the mridangam, ghatam, kanjira
                                                   * alone, the koraippu, a faran; the mohara (4 cycles), the korvai
                                                   * landing on a samam, all three; then the line at the eduppu */
        if (c->muted == 7)                        /* (no drum playing: the song goes on) */
            break;
        c->tn_rep = c->form == CF_MAIN ? clampi(16 * TALA_TPA / C, 1, 3) : 1;   /* (a concert's main piece: each longer) */
        c->tn_cyc = c->temple ? 4 * c->tn_rep + 1 : 8 * c->tn_rep + TALA_KORAIPPU + 1;   /* (the temple's: the tavil alone, a faran) */
        c->tn_at = c->g0 + (c->t_at - c->g0 + (uint32_t)C - 1) / (uint32_t)C * (uint32_t)C;
        c->mh_at = c->tn_at + (uint32_t)(c->tn_cyc * C);
        c->kv_cyc = C >= 8 * TALA_TPA ? 1 : 2;
        c->kv_at = c->mh_at + (uint32_t)(4 * C);
        c->t_at = c->kv_at + (uint32_t)(c->kv_cyc * C + c->eduppu);
        break;
    case IT_FINAL:
        c->dens = 1;
        if (c->stage == CS_PALLAVI)
            sing_pl(c, &c->theme, 0x7FFF, 1, 1, PT_CLOSE);
        else
            sing(c, &c->theme, 0x7FFF, PT_CLOSE);
        break;
    case IT_TURNS:
        c->dens = a < 2 ? 1 : 2;
        koraippu(c, a);
        break;
    case IT_GRAND:
        c->dens = 2;
        grand_korvai(c);
        break;
    case IT_VARNAM:
        c->dens = 1;
        varnam_row(c, varnam_score(c, a), 0);
        break;
    case IT_VFAST:                                /* the second speed: two rows in the cycle */
        c->dens = 2;
        varnam_row(c, varnam_score(c, a), 1);
        varnam_row(c, varnam_score(c, a + 1), 1);
        break;
    case IT_RAGA:
        if (a > COMP_RGM)                         /* (setting out) */
            rgm_choose(c), a = 1;
        raga_to(c, a);
        break;
    case IT_BARE:
        c->dens = a < 4 ? 1 : 2;
        c->bare = 1;
        swara_round(c, a);
        c->bare = 0;
        break;
    default:                                      /* IT_CLOSE: Sa, held to the next samam; the mridangam's last stroke */
        c->close_at = c->t_at - (uint32_t)c->eduppu;
        note(c, 0, C - c->eduppu, RAGA_NONE, RAGA_NONE, PT_CLOSE, 96, 0, 1);
        break;
    }
    c->item++;
}

static void item(comp_t *c, int k, int arg, int stage)
{
    if (c->nitem < COMP_ITEMS) {
        c->it[c->nitem] = (uint8_t)k;
        c->iarg[c->nitem] = (uint8_t)arg;
        c->istage[c->nitem] = (uint8_t)stage;
        c->nitem++;
    }
}

static void koraippu_items(comp_t *c, int stage)   /* as far down as the raga can come back to the swara */
{
    int k, lo = lowest(G(c)), hi = highest(G(c)), E = landing(c, lo, hi);
    if (!turn_count(c, turn_len(c, 0), c->theme.L[c->theme.n - 1], E, lo, hi))
        return;                                   /* (the line's last swara has no way to the turns') */
    for (k = 0; (!c->temple || c->acc) && turn_len(c, k) && (!k || turn_count(c, turn_len(c, k), E, E, lo, hi)); k++)
        item(c, IT_TURNS, k, stage);
}

static void begin_tala(comp_t *c, int stage)
{
    int k, auto_ = c->cfg.stage == CS_AUTO, own = SWARAM_OWN(c), swst = auto_ ? CS_SWARAM : stage;
    c->g0 = c->grid = (c->now + TALA_TPA - 1) / TALA_TPA * TALA_TPA;
    if (stage == CS_PALLAVI) {                    /* samam, or 1/2, 1, 1 1/2 aksharas after: a purvangam of >= 1 1/2 */
        int top = (TL(c)->anga[0] * TALA_TPA - 3 * PULSE) / PULSE;
        c->eduppu = rint_(c, 0, top < 3 ? top : 3) * PULSE;
    } else
        c->eduppu = c->cfg.tala == TALA_ADI && chance(c, 40) ? PULSE : 0;   /* samam, or arai idam */
    c->t_at = c->grid + (uint32_t)c->eduppu;
    c->user_on = c->user.n >= 3 && c->user_raga == c->cfg.raga && !c->mangalam;
    c->nitem = c->item = c->nbn = c->kv_cyc = c->sang_k = c->un_n = c->tn_cyc = 0;
    c->tn_at = c->mh_at = 0;
    c->close_at = 0xFFFFFFFFu;
    c->tseed = rnd(c);
    c->cycle = 0;
    c->dens = 0;
    if (stage == CS_PALLAVI) {                    /* line x2, niraval x3 (or 2), trikalam, swaras, line, tani, line, Sa */
        make_pallavi(c);
        item(c, IT_THEME, 0, stage);
        item(c, IT_THEME, 0, stage);
        for (k = 1; k <= c->pl_nn; k++) {
            item(c, IT_NIRAVAL, k, stage);
            if (c->acc)
                item(c, IT_NIRAVAL, k | COMP_IT_VIOLIN, stage);
        }
        item(c, IT_TRIK, 0, stage);
        item(c, IT_TRIK, 1, stage);
        for (k = 0; k < 2; k++)
            item(c, IT_TRIK, 2, stage);
        for (k = 0; k < 3; k++)
            item(c, IT_TRIK, 3, stage);
        for (k = 0; k < 6; k++) {
            if (k == 5 && c->form) {              /* (a concert's: the koraippu, then the crowning korvai) */
                if (c->ask.stage == CS_CONCERT_RGM)
                    ragamalika(c, stage);
                item(c, IT_THEME, 0, stage);
                koraippu_items(c, stage);
            }
            item(c, IT_SWARA, k, stage);
            if (c->acc)
                item(c, IT_SWARA, k | COMP_IT_VIOLIN, stage);
        }
        item(c, IT_THEME, 0, stage);
        item(c, IT_KORVAI, 0, stage);
        item(c, IT_FINAL, 0, stage);
        item(c, IT_CLOSE, 0, stage);
        return;
    }
    if (c->form == CF_VARNAM) {                   /* as sung: pallavi and anupallavi twice, the muktayi; all that again in
                                                   * the second speed; the pallavi; the charanam twice, then after each of
                                                   * its swaras (rows of one name; the first half's are in pairs) */
        const piece_t *v = varnam_of(c->cfg.raga, c->cfg.tala);
        int r = 0, e, ch = 0;
        c->t_at -= (uint32_t)c->eduppu, c->eduppu = 0;
        for (; r < v->n; r = e) {
            const char *s = v->rows[r].section;
            int full = v->tala != TALA_ADI;       /* (these are written out: after the muktayi the pallavi's return, the
                                                   * charanam after each of its swaras, as the swaras lead into it) */
            int twice = s[0] == 'P' ? !full || !r : s[0] == 'A' || (s[0] == 'C' && s[2] == 'A' && !full), t;   /* (CHARANAM, not CHITTAI) */
            for (e = r; e < v->n && v->rows[e].section[0] == s[0] && v->rows[e].section[2] == s[2] && verse_no(v->rows[e].section) == verse_no(s); e++)
                ;
            for (t = 0; t < 1 + twice; t++)
                for (k = r; k < e; k++)
                    item(c, IT_VARNAM, k, stage);
            if (s[0] == 'M') {
                int n = c->nitem, i;              /* (this stage's items so far: the first half) */
                for (i = 0; i < n; i += 2)
                    item(c, IT_VFAST, c->iarg[i], stage);
            }
            if (s[0] == 'M' && !full)
                for (k = 0; k < v->n && v->rows[k].section[0] == 'P'; k++)
                    item(c, IT_VARNAM, k, stage);
            if (s[0] == 'C' && s[2] == 'A')
                ch = r;
            else if (ch && !full)
                item(c, IT_VARNAM, ch, stage);
        }
        item(c, IT_CLOSE, 0, stage);
        return;
    }
    make_theme(c);
    if (c->form == CF_MAIN) {                     /* the line, its sangatis; swaras in the first speed, the second, the
                                                   * koraippu, flowing, the large korvai; the line; the tani */
        static const uint8_t R[6] = {0, 1, 2, 2, 3, 4};
        item(c, IT_THEME, 0, CS_KRITI);
        item(c, IT_THEME, 0, CS_KRITI);
        for (k = 1; k <= 3; k++) {
            item(c, IT_SANG, k, CS_KRITI);
            item(c, IT_SANG, k, CS_KRITI);
        }
        c->pl_nn = kriti_niraval(c);              /* the niraval: the line, then sung anew, the violin answering; faster */
        if (c->pl_nn)
            item(c, IT_THEME, 0, CS_KRITI);
        for (k = 1; k <= c->pl_nn; k++) {
            item(c, IT_NIRAVAL, k, CS_KRITI);
            if (c->acc)
                item(c, IT_NIRAVAL, k | COMP_IT_VIOLIN, CS_KRITI);
        }
        for (k = 0; k < 2 && c->pl_nn; k++)
            item(c, IT_NIRAVAL, 4, CS_KRITI);
        for (k = 0; k < 6; k++) {
            item(c, IT_SWARA, R[k], CS_SWARAM);
            if (c->acc)
                item(c, IT_SWARA, R[k] | COMP_IT_VIOLIN, CS_SWARAM);
        }
        item(c, IT_THEME, 0, CS_SWARAM);
        koraippu_items(c, CS_SWARAM);
        item(c, IT_SWARA, 4, CS_SWARAM);
        item(c, IT_GRAND, 0, CS_SWARAM);
        item(c, IT_THEME, 0, CS_SWARAM);
        item(c, IT_KORVAI, 0, CS_SWARAM);
        item(c, IT_FINAL, 0, CS_SWARAM);
        item(c, IT_CLOSE, 0, CS_SWARAM);
        return;
    }
    if (c->form == CF_BRISK || c->form == CF_SLOW || c->form == CF_LIGHT) {
        int sw = c->form == CF_BRISK ? 5 : c->form == CF_SLOW ? 3 : 0;
        item(c, IT_THEME, 0, CS_KRITI);
        item(c, IT_THEME, 0, CS_KRITI);
        for (k = 1; k <= 3; k++) {
            item(c, IT_SANG, k, CS_KRITI);
            item(c, IT_SANG, k, CS_KRITI);
        }
        if (!sw) {                                /* (a light piece: the line again, then its fullest sangati) */
            item(c, IT_THEME, 0, CS_KRITI);
            item(c, IT_SANG, 3, CS_KRITI);
            item(c, IT_THEME, 0, CS_KRITI);
        }
        for (k = 0; k < sw; k++) {
            item(c, IT_SWARA, k, CS_SWARAM);
            if (c->acc)
                item(c, IT_SWARA, k | COMP_IT_VIOLIN, CS_SWARAM);
        }
        item(c, IT_FINAL, 0, CS_KRITI);
        item(c, IT_CLOSE, 0, CS_KRITI);
        return;
    }
    if (c->mangalam) {                            /* the mangalam: the line twice, its closing statement, Sa */
        item(c, IT_THEME, 0, CS_KRITI);
        item(c, IT_THEME, 0, CS_KRITI);
        item(c, IT_FINAL, 0, CS_KRITI);
        item(c, IT_CLOSE, 0, CS_KRITI);
        return;
    }
    if (stage == CS_KRITI) {
        item(c, IT_THEME, 0, CS_KRITI);
        item(c, IT_THEME, 0, CS_KRITI);
        for (k = 1; k <= 3; k++) {
            item(c, IT_SANG, k, CS_KRITI);
            item(c, IT_SANG, k, CS_KRITI);
        }
    } else
        item(c, IT_THEME, 0, CS_SWARAM);
    if (stage == CS_SWARAM || auto_) {
        static const uint8_t R[6] = {0, 1, 2, 2, 3, 4};       /* (SWARAM alone: the first speed, the second, the koraippu, */
        for (k = 0; k < 6; k++) {                              /*  flowing, the large korvai, as the concert's main piece) */
            item(c, IT_SWARA, own ? R[k] : k, swst);
            if (c->acc)
                item(c, IT_SWARA, (own ? R[k] : k) | COMP_IT_VIOLIN, swst);
        }
        if (own) {
            item(c, IT_THEME, 0, swst);
            koraippu_items(c, swst);
            item(c, IT_SWARA, 4, swst);
            item(c, IT_GRAND, 0, swst);
        }
        item(c, IT_THEME, 0, swst);                /* the line resumes where the korvai lands */
        item(c, IT_KORVAI, 0, swst);
    }
    item(c, IT_FINAL, 0, swst);
    item(c, IT_CLOSE, 0, swst);
}

static void stroke_ev(comp_t *c, comp_ev_t *e, uint32_t at, const stroke_t *s, int part)
{
    comp_ev_t z = {0};
    *e = z;
    e->at = at + s->tick;
    e->dur = (uint16_t)tala_matra_ticks(TL(c));
    e->kind = EV_STROKE;
    e->stage = (uint8_t)c->ist;
    e->part = (uint8_t)part;
    e->section = (uint8_t)c->item;
    e->prev = e->next = RAGA_NONE;
    e->vel = s->vel;
    e->stroke = s->stroke;
    e->piece = c->piece;
}

static void next_stage(comp_t *c);

#define NST 256                                   /* strokes in one cycle, at most (all three players: 3 x 64, Adi 2-kalai) */
#define NS1 320                                   /* one player's strokes a build (a 4-cycle mohara or korvai in 2-kalai) */

static int tutti(comp_t *c, comp_ev_t *st, int ns, uint32_t at, const stroke_t *s, int part)   /* all three */
{
    int p;
    for (p = 0; p < (c->duo ? 2 : TL_NPLAYER) && ns < NST; p++) {
        stroke_t z = *s;
        z.stroke = (uint8_t)tala_on(p, s->stroke);
        stroke_ev(c, &st[ns++], at, &z, part);
    }
    return ns;
}

static void st_add(comp_t *c, comp_ev_t *st, int *ns, uint32_t at, const stroke_t *s)   /* an accompanying stroke,
                                                                                         * after any at its tick */
{
    comp_ev_t e;
    int j;
    if (c->duo && tala_player(s->stroke) == TL_KANJIRA)
        return;
    stroke_ev(c, &e, at, s, PT_UPA);
    for (j = (*ns)++; j > 0 && st[j - 1].at > e.at; j--)
        st[j] = st[j - 1];
    st[j] = e;
}

/* whose solo it is: p's; for a muted ghatam or kanjira the other one's, else the mridangam's; for a muted mridangam the
 * ghatam's, else the kanjira's */
static int soloist(const comp_t *c, int p)
{
    int q = p ? TL_NPLAYER - p : TL_GHATAM;
    return !(c->muted >> p & 1) ? p : !(c->muted >> q & 1) ? q : p ? TL_MRIDANGAM : TL_KANJIRA;
}

/* one cycle: the items it needs built, its strokes, and the lead's notes that start in it, in time order */
static void tala_cycle(comp_t *c)
{
    const tala_t *t = TL(c);
    int C = cyc(c), ns = 0, i, j, k, m;
    uint32_t at = c->grid, endc = at + (uint32_t)C;
    static stroke_t s[NS1];                       /* (static: the audio interrupt's stack is small) */
    static comp_ev_t st[NST] SCORE_POOL;                     /* (one composer runs at a time: the scratch is shared) */
    while (c->item < c->nitem && c->t_at < endc)
        build_item(c);
    if (c->item >= c->nitem && c->t_at <= at && !c->nbn) {
        c->now = at;
        next_stage(c);
        return;
    }
    if (at >= c->close_at) {
        if (at == c->close_at) {                  /* the end: one stroke on both heads, on samam */
            stroke_t z = {0, VX_MR_THAM, 112};
            stroke_ev(c, &st[ns++], at, &z, PT_CLOSE);
        }
    } else if (c->tn_cyc && at >= c->tn_at && at < c->mh_at) {   /* the tani */
        int k = (int)((at - c->tn_at) / (uint32_t)C), p, solo = (c->temple ? 4 : 8) * c->tn_rep;
        k = k < solo ? k / c->tn_rep : k - solo + solo / c->tn_rep;
        if (c->temple && k >= 4)                  /* the periya melam's tani: the tavil alone (in tisra too), then the
                                                   * faran; no ghatam, no kanjira, no koraippu [NADASWARAM_RESEARCH] */
            k = 8 + TALA_KORAIPPU;
        p = soloist(c, k < 4 ? TL_MRIDANGAM : k < 6 ? TL_GHATAM : TL_KANJIRA);
        if (k >= 8 && k < 8 + TALA_KORAIPPU) {   /* the koraippu: tala_koraippu puts each turn on its instrument */
            m = tala_koraippu(t, 7 & ~c->muted, c->tseed, k - 8, s, NS1);
            for (i = 0; i < m && ns < NST; i++)
                stroke_ev(c, &st[ns++], at, &s[i], PT_KORAIPPU);
        } else if (k >= 8) {                      /* the faran, all three */
            m = tala_theka(t, c->cycle, 3, c->tseed, s, 64);
            for (i = 0; i < m; i++)
                ns = tutti(c, st, ns, at, &s[i], PT_TANI);
        } else {                                  /* each alone, sparser then busier: the mridangam's second pair in
                                                   * tisra */
            int part = k == 2 || k == 3 ? PT_TISRA : p == TL_MRIDANGAM ? PT_TANI : p == TL_GHATAM ? PT_GHATAM : PT_KANJIRA;
            m = part == PT_TISRA ? tala_tisra(t, c->cycle, k - 1, c->tseed, s, 64)
                                 : tala_theka(t, c->cycle, 1 + (k & 1), c->tseed ^ (uint32_t)p * 0x9E37u, s, 64);
            for (i = 0; i < m && ns < NST; i++) {
                stroke_t z = s[i];
                z.stroke = (uint8_t)tala_on(p, z.stroke);
                stroke_ev(c, &st[ns++], at, &z, part);
            }
        }
    } else if (c->tn_cyc && at >= c->mh_at && at < c->kv_at) {   /* the mohara */
        m = tala_mohara(t, c->tseed, s, NS1);
        for (i = 0; i < m; i++) {
            uint32_t tk = c->mh_at + s[i].tick;
            if (tk >= at && tk < endc) {
                stroke_t z = s[i];
                z.tick = (uint16_t)(tk - at);
                ns = tutti(c, st, ns, at, &z, PT_MOHARA);
            }
        }
    } else if (c->kv_cyc && at >= c->kv_at && at < c->kv_at + (uint32_t)(c->kv_cyc * C)) {
        m = tala_korvai(t, c->kv_cyc, c->tseed, s, NS1, 0, 0);
        for (i = 0; i < m; i++) {
            uint32_t tk = c->kv_at + s[i].tick;
            if (tk >= at && tk < endc) {
                stroke_t z = s[i];
                z.tick = (uint16_t)(tk - at);
                ns = tutti(c, st, ns, at, &z, PT_KORVAI);
            }
        }
    } else {
        int land = c->kv_cyc && at == c->kv_at + (uint32_t)(c->kv_cyc * C);
        m = tala_theka(t, c->cycle, c->dens, c->tseed, s, 64);
        if (c->stage == CS_PALLAVI)
            m = pl_accents(c, s, m, at, endc);
        if (land) {                               /* the korvai's landing stroke takes the samam */
            int q = tala_korvai(t, c->kv_cyc, c->tseed, s + 64, 96, 0, 0);
            stroke_t z = s[64 + q - 1];
            z.tick = 0;
            for (i = 0; c->stage == CS_PALLAVI && i < m; i++)   /* (the line's eduppu on it: as strong as any) */
                z.vel = s[i].vel > z.vel ? s[i].vel : z.vel;
            ns = tutti(c, st, ns, at, &z, PT_KORVAI);
        }
        for (i = 0; i < m && ns < NST; i++)
            if (!(land && s[i].tick == 0) && !(c->un_n && at + s[i].tick >= c->un_lo && at + s[i].tick < c->un_hi))
                stroke_ev(c, &st[ns++], at, &s[i], PT_THEKA);
        for (i = 0; i < c->un_n && ns < NST; i++)  /* the lead's korvai, in unison */
            if (c->un_at[i] >= at && c->un_at[i] < endc) {
                stroke_t z = {(uint16_t)(c->un_at[i] - at), c->un_st[i], c->un_vel[i]};
                comp_ev_t e;
                stroke_ev(c, &e, at, &z, PT_UNISON);
                for (j = ns++; j > 0 && st[j - 1].at > e.at; j--)
                    st[j] = st[j - 1];
                st[j] = e;
                if (c->un_st[i] == VX_MR_DHOM)    /* each statement's held last: the ghatam and kanjira with it */
                    for (k = TL_GHATAM; k <= TL_KANJIRA && ns < NST; k++) {
                        stroke_t u = z;
                        u.stroke = (uint8_t)tala_on(k, z.stroke);
                        u.vel = (uint8_t)(z.vel * 3 / 4);
                        st_add(c, st, &ns, at, &u);
                    }
            }
        {                                         /* the ghatam and kanjira, softly, where the mridangam plays */
            stroke_t u[128];
            int nu = tala_upa(t, s, m, c->temple, c->morsing, c->dens, c->cycle, c->tseed, u, 128);
            if (c->muted >> TL_GHATAM & 1 && !c->temple && !c->morsing)   /* (the kanjira alone with him: twice as strong) */
                for (i = 0; i < nu; i++)
                    if (tala_player(u[i].stroke) == TL_KANJIRA)
                        u[i].vel = (uint8_t)clampi(2 * u[i].vel, 1, 127);
            for (i = 0; i < nu && ns < NST; i++)
                if (!(land && u[i].tick == 0) && !(c->un_n && at + u[i].tick >= c->un_lo && at + u[i].tick < c->un_hi))
                    st_add(c, st, &ns, at, &u[i]);
        }
    }
    for (k = 0; k < c->nbn && c->nb[k].at < endc; k++)
        ;
    for (i = j = 0; i < ns || j < k;) {           /* merge: strokes before notes at the same tick */
        if (j >= k || (i < ns && st[i].at <= c->nb[j].at))
            push(c, &st[i++]);
        else
            push(c, &c->nb[j++]);
    }
    for (i = k; i < c->nbn; i++)
        c->nb[i - k] = c->nb[i];
    c->nbn -= k;
    c->grid = endc;
    c->cycle++;
    if (c->now < endc)
        c->now = endc;
}

/* ------------------------------------------------------------------ the stage --- */
static void begin(comp_t *c, int stage)
{
    c->stage = stage;
    c->sec = c->phrase = 0;
    c->last = 0;
    if (stage == CS_TANAM) {
        c->now = (c->now + TALA_TPA - 1) / TALA_TPA * TALA_TPA;   /* on the akshara grid */
        plan_tanam(c);
    } else if (stage == CS_KRITI || stage == CS_SWARAM || stage == CS_PALLAVI)
        begin_tala(c, stage);
    else {
        c->al_t0 = c->now;
        plan_alapana(c);
    }
}

#define VT_PCT 52u                        /* the violin's alapana cut at 0.52x the lead's: its close brings it to 0.56..0.69x
                                          * (median 0.60; measured in concert 0.61, IQR 0.52..0.70) */

/* ------------------------------------------------------------------ the concert --- */
/* The supporting items' ragas, by their place: all with phrases set by hand. */
static const uint8_t BRISK[] = {0, 1, 19, 24, 27, 28, 39, 50, 67, 78, 88, 89, 90};   /* Hamsadhwani, Mohanam, Amritavarshini,
    * Valaji, Vasantha, Malayamarutham, Arabhi, Gambheeranattai, Lalitha, Pantuvarali, Sriranjani, Suddhadhanyasi, Suddhasaveri */
static const uint8_t WEIGHTY[] = {3, 4, 5, 6, 7, 11, 12, 15, 16, 17, 44, 49, 52, 54, 61, 80, 87, 96};   /* Hindolam,
    * Kharaharapriya, Kalyani, Shubhapantuvarali, Todi, Shankarabharanam, Mayamalavagowla, Shanmukhapriya, Keeravani, Charukesi,
    * Chakravakam, Dharmavati, Gourimanohari, Harikambhoji, Kambhoji, Poorvikalyani, Simhendramadhyamam, Varali */
static const uint8_t LIGHTS[] = {2, 3, 21, 22, 26, 29, 37, 38, 45, 47, 89};   /* Revati, Hindolam, Sivaranjani, Hamsanandi,
    * Khamas, Abheri, Madhuvanti, Bageshri, Chandrakauns, Darbarikanada, Suddhadhanyasi */

int comp_unlike(int a, int b)             /* how far apart two ragas sound: swaras in one alone, a different Ma three more */
{
    unsigned m[2] = {0, 0}, x;
    int i, j, d = 0;
    for (j = 0; j < 2; j++) {
        const raga_t *g = raga_get(j ? b : a);
        for (i = 0; i < g->n; i++)
            m[j] |= 1u << g->sthana[i];
    }
    for (x = m[0] ^ m[1]; x; x &= x - 1)
        d++;
    if ((m[0] & 1u << S_M1 && m[1] & 1u << S_M2 && !(m[1] & 1u << S_M1)) ||
        (m[0] & 1u << S_M2 && m[1] & 1u << S_M1 && !(m[0] & 1u << S_M1)))
        d += 3;
    return d;
}

int comp_rtp(int raga)                    /* all but those a source names as unsuited to the long alapana it opens with */
{
    return raga != RAGA_AHIRI && raga != RAGA_PUNNAGAVARALI;
}

static const uint8_t FEELS[RAGA_N] = {     /* [docs/FEELING.md] a bit for each feeling, FEEL_MORNING the lowest; 64, 128: a source names its feeling, its hour: tools/feelings.py */
    198, 198, 99, 250, 243, 214, 98, 243, 233, 199, 198, 198, 203, 218, 75, 226, 226, 226, 225, 70, 227, 242, 243, 251, 197,
    241, 211, 222, 205, 114, 70, 122, 242, 70, 225, 227, 134, 210, 210, 199, 198, 6, 201, 197, 235, 178, 215, 226, 197, 226,
    71, 215, 210, 70, 214, 234, 133, 70, 34, 70, 6, 215, 70, 99, 50, 199, 197, 250, 114, 215, 201, 199, 241, 86, 70,
    242, 211, 70, 250, 135, 242, 22, 169, 202, 74, 98, 210, 227, 199, 225, 197, 50, 6, 221, 34, 86, 226, 22, 34, 6,
    242, 71, 227, 199, 234, 211, 106, 225, 226, 82, 99, 122, 122, 215, 241, 70, 99, 98, 210, 214, 78, 6, 134, 6, 98,
    42, 35, 41, 33, 171, 34, 34, 199, 50, 227, 41, 6, 7, 34, 33, 98, 34, 97, 33, 33, 34, 106, 6, 34, 6,
    209, 135, 242, 147,
};
static const uint8_t AGAINST[FEEL_N] = {[FEEL_MORNING] = FEEL_EVENING, [FEEL_EVENING] = FEEL_MORNING, [FEEL_JOY] = FEEL_TENDER, [FEEL_TENDER] = FEEL_JOY};
int comp_feel_known(int raga) { return FEELS[raga] >> 6; }
int comp_feels(int feel, int raga) { return feel > 0 && feel < FEEL_N && FEELS[raga] >> (feel - 1) & 1; }
static int feels_wrong(int feel, int raga) { return AGAINST[feel] && comp_feels(AGAINST[feel], raga) && !comp_feels(feel, raga); }
void comp_feel(comp_t *c, int feel) { c->feel = (uint8_t)clampi(feel, 0, FEEL_N - 1); }
int comp_feel_main(int feel, int raga, int rtp, uint32_t seed)      /* (the main loop's) none again until each has had its turn */
{
    static uint32_t led[(RAGA_N + 31) / 32];
    uint8_t can[RAGA_N];
    int i, n = 0, go;
    for (go = 0; go < 2 && !n; go++)
        for (i = 0; i < RAGA_N; i++) {
            if (!comp_feels(feel, i)) continue;
            if (go) led[i / 32] &= ~(1u << i % 32);
            if (i != raga && i != RAGA_MADHYAMAVATI && !(rtp && !comp_rtp(i)) && !(led[i / 32] >> i % 32 & 1)) can[n++] = (uint8_t)i;
        }
    if (!n) return raga;
    i = can[(seed * 2654435761u >> 16) % (uint32_t)n];
    led[i / 32] |= 1u << i % 32;
    return i;
}
static int in_(const uint8_t *l, int n, int r)
{
    while (n--) if (l[n] == r) return 1;
    return 0;
}
static int feel_raga(comp_t *c, const uint8_t *from, int next)   /* one of the feeling's ragas for a supporting piece, -1: none fits */
{
    int i, k, nc = 0, least = 255;
    uint8_t cand[RAGA_N];
    for (i = 0; i < RAGA_N; i++) {
        if (!comp_feels(c->feel, i) || i == c->ask.raga || i == RAGA_MADHYAMAVATI) continue;
        if (from == BRISK && !in_(BRISK, sizeof BRISK, i)) continue;      /* (no quick piece but in those; no light one in a raga of */
        if (from == LIGHTS && !in_(LIGHTS, sizeof LIGHTS, i) &&           /* weight, nor in a parent scale) */
            (in_(WEIGHTY, sizeof WEIGHTY, i) || raga_get(i)->kind[0] == 'M')) continue;
        for (k = 0; k < c->nset && c->set[k].raga != i; k++) {}
        if (k < c->nset || comp_unlike(c->set[c->nset - 1].raga, i) < 3 || (next >= 0 && comp_unlike(next, i) < 3)) continue;
        cand[nc++] = (uint8_t)i;
    }
    for (i = 0; i < nc; i++)
        least = c->heard[cand[i]] < least ? c->heard[cand[i]] : least;
    for (i = k = 0; i < nc; i++)
        if (c->heard[cand[i]] == least)
            cand[k++] = cand[i];
    return k ? cand[rint_(c, 0, k - 1)] : -1;
}

static int pick_raga(comp_t *c, const uint8_t *from, int n, int next)   /* unlike the item before (and next, if any), not
                                                                         * in the concert yet, not the mangalam's */
{
    int need, i, k, cand[32], nc;
    if (c->feel && c->nset && (i = feel_raga(c, from, next)) >= 0)
        return i;
    for (need = 8;; need--) {                     /* (8..5: nor in the concert before) */
        for (nc = 0, i = 0; i < n; i++) {
            int r = from[i], ok = r != c->ask.raga && r != RAGA_MADHYAMAVATI && !feels_wrong(c->feel, r);
            for (k = 0; k < c->nset; k++)
                ok &= c->set[k].raga != r;
            for (k = 0; k < COMP_SET && need > 4; k++)
                ok &= c->past[k].raga != r || c->past[k].form == CF_NONE;
            if (c->nset)
                ok &= comp_unlike(c->set[c->nset - 1].raga, r) >= (need > 4 ? need - 4 : need);
            if (next >= 0)
                ok &= comp_unlike(next, r) >= (need > 4 ? need - 4 : need);
            if (ok)
                cand[nc++] = r;
        }
        if (nc) {                                 /* of these, one of the least heard */
            int least = 255, m = 0;
            for (i = 0; i < nc; i++)
                least = c->heard[cand[i]] < least ? c->heard[cand[i]] : least;
            for (i = 0; i < nc; i++)
                if (c->heard[cand[i]] == least)
                    cand[m++] = cand[i];
            return cand[rint_(c, 0, m - 1)];
        }
    }
}
static int pick_tala(comp_t *c, int next)     /* never the tala of the item before, nor of the next */
{
    static const uint8_t T[4] = {TALA_ADI, TALA_RUPAKA, TALA_MISRA_CHAPU, TALA_KHANDA_CHAPU};
    int t;
    do
        t = T[rint_(c, 0, 3)];
    while ((c->nset && c->set[c->nset - 1].tala == t) || t == next);
    return t;
}
static void set_add(comp_t *c, int form, int raga, int tala, int pct)
{
    comp_item_t it = {(uint8_t)raga, (uint8_t)tala, (uint8_t)form, (uint8_t)pct};
    c->set[c->nset++] = it;
    if (form != CF_VARNAM && ++c->heard[raga] == 255)   /* (the varnams have their own turns: vsung) */
        for (raga = 0; raga < RAGA_N; raga++)
            c->heard[raga] = 0;
}

static void plan_concert(comp_t *c)
{
    int i, k, v[PIECES], nv = 0, last;
    uint64_t lastv = c->vsung ? 1ull << c->vlast : 0;
    for (i = 0; i < COMP_SET; i++)
        c->past[i] = c->set[i], c->set[i].form = CF_NONE;
    c->nset = 0;
    /* most concerts open with a varnam, the others with one more brisk piece. No varnam comes again before every other
     * that suits the main raga has been sung */
    for (k = 0; k < 2 && !nv; k++) {
        for (i = 0; i < PIECES; i++)
            if (pieces[i].varnam && !(c->vsung >> i & 1) && comp_unlike(pieces[i].id, c->ask.raga) >= 3)
                v[nv++] = i;
        for (i = 0; i < nv && lastv; i++)         /* (nor two in one raga in a row, while another is left) */
            if (nv > 1 && pieces[v[i]].id == pieces[c->vlast].id)
                v[i--] = v[--nv];
        for (i = last = 0; c->feel && i < nv; i++)       /* (the feeling's own varnams first, then those not against it) */
            last |= comp_feels(c->feel, pieces[v[i]].id);
        for (i = 0; c->feel && i < nv; i++)
            if (last ? !comp_feels(c->feel, pieces[v[i]].id) : feels_wrong(c->feel, pieces[v[i]].id))
                v[i--] = v[--nv];
        if (!nv)
            c->vsung &= lastv;                    /* (all sung: again, but not the last one) */
    }
    i = nv ? v[rint_(c, 0, nv - 1)] : 0;
    if (nv && chance(c, 75))
        c->vsung |= 1ull << i, c->vlast = (uint8_t)i, set_add(c, CF_VARNAM, pieces[i].id, pieces[i].tala, 100);
    else {
        if (!nv)
            c->vsung = 0;                         /* (only one suits this raga: every other concert) */
        set_add(c, CF_BRISK, pick_raga(c, BRISK, sizeof BRISK, -1), pick_tala(c, -1), 105);
    }
    set_add(c, CF_BRISK, pick_raga(c, BRISK, sizeof BRISK, -1), pick_tala(c, -1), 115);
    set_add(c, CF_SLOW, pick_raga(c, WEIGHTY, sizeof WEIGHTY, c->ask.raga), pick_tala(c, c->ask.tala), 85);
    set_add(c, CF_MAIN, c->ask.raga, c->ask.tala, 100);
    set_add(c, CF_LIGHT, pick_raga(c, LIGHTS, sizeof LIGHTS, -1), pick_tala(c, -1), 100);
    set_add(c, CF_LIGHT, pick_raga(c, LIGHTS, sizeof LIGHTS, -1), pick_tala(c, -1), 115);
    last = c->set[c->nset - 1].tala == TALA_ADI ? TALA_RUPAKA : TALA_ADI;
    set_add(c, CF_MANGALAM, RAGA_MADHYAMAVATI, last, 85);
}

static void begin(comp_t *c, int stage);
static void concert_item(comp_t *c, int i)
{
    comp_item_t *it = &c->set[i];
    comp_ev_t e = {0};
    if (i + 2 == c->nset && c->user.n >= 3 &&     /* the last light piece: the player's line comes back, in its own raga
                                                   * (unless that raga's piece just sang it) */
        !(c->user_sung && (c->user_raga == c->ask.raga || c->user_raga == it[-1].raga)))
        it->raga = (uint8_t)c->user_raga, e.accent = 1;
    c->nidea = c->mtn = c->nused = 0;
    c->si = i;
    c->form = it->form;
    c->cfg = c->ask;
    c->cfg.raga = it->raga, c->cfg.tala = it->tala;
    c->cfg.kalam = comp_pace(c->ask.kalam, c->form, it->pct);
    c->cfg.stage = it->form == CF_MAIN ? CS_AUTO : CS_KRITI;
    c->mangalam = it->form == CF_MANGALAM;
    e.at = c->now;
    e.dur = 1;
    e.kind = EV_ITEM;
    e.stage = CS_KRITI;
    e.vel = it->raga, e.depth = it->tala, e.stroke = it->pct;
    e.part = it->form, e.section = (uint8_t)i;
    e.piece = c->piece;
    e.prev = e.next = RAGA_NONE;
    push(c, &e);
    c->now += (uint32_t)comp_ticks(c->cfg.kalam, i ? 2500 : 0);   /* (the drone alone, the new raga named) */
    begin(c, it->form == CF_MAIN || it->form == CF_SLOW ? CS_ALAPANA : CS_KRITI);
}

static void next_stage(comp_t *c)
{
    int s = c->cfg.stage;
    if (c->mangalam) {                            /* the mangalam sung: the concert is over */
        c->done = 1;
        return;
    }
    if (c->stage == CS_ALAPANA && c->acc && !c->vturn) {   /* the violin's own alapana, at once [VIOLIN_RESEARCH] */
        uint32_t r = c->rng, len = c->now - c->al_t0;
        c->vturn = 1;
        c->en = 0;                                /* (its echoes end where its alapana begins) */
        c->vt_end = c->now + len * VT_PCT / 100u;    /* (the close's phrases bring it to about 0.61x) */
        c->rng = c->vrng;
        c->sec = c->phrase = 0;
        c->last = 0;
        plan_alapana(c);
        c->vrng = c->rng, c->rng = r;
        return;
    }
    c->vturn = 0;
    if (c->user_on && ++c->user_sung >= c->user_keep && c->user_keep)   /* (the line sung for as long as it is kept) */
        c->user.n = 0;
    c->user_on = 0;
    if (c->form) {                                /* the concert: the item's next part, or the next item */
        c->piece++;
        c->now += (uint32_t)comp_ticks(c->cfg.kalam, 1500);
        if (c->stage == CS_ALAPANA)
            begin(c, c->form == CF_MAIN ? CS_TANAM : CS_KRITI);
        else if (c->stage == CS_TANAM)
            begin(c, c->ask.stage >= CS_CONCERT_RTP && comp_rtp(c->cfg.raga) ? CS_PALLAVI : CS_KRITI);
        else
            concert_item(c, c->si + 1);
        return;
    }
    if (s == CS_AUTO)                             /* the concert arc: alapana, tanam, kriti (to its close), a new piece */
        s = c->stage == CS_ALAPANA ? CS_TANAM : c->stage == CS_TANAM ? CS_KRITI : CS_ALAPANA;
    if (s == CS_ALAPANA || c->cfg.stage != CS_AUTO)
        c->piece++;
    c->now += (uint32_t)comp_ticks(c->cfg.kalam, 1500);
    begin(c, s);
}

static void generate(comp_t *c)
{
    if (c->stage == CS_KRITI || c->stage == CS_SWARAM || c->stage == CS_PALLAVI) {
        tala_cycle(c);
        return;
    }
    if (c->vturn && (!c->acc || c->now >= c->vt_end) && c->sec < c->nsec - 1) {
        c->sec = c->nsec - 1;                     /* the violin's alapana: to its close, on Sa, near 0.61x the lead's */
        c->phrase = c->plan[c->sec].nph - 1;
    }
    if (c->stage == CS_TANAM)
        tanam_phrase(c);
    else if (c->vturn) {
        uint32_t r = c->rng;                      /* (on the violin's stream) */
        c->rng = c->vrng;
        alapana_phrase(c);
        c->vrng = c->rng, c->rng = r;
    } else
        alapana_phrase(c);
    if (++c->phrase >= c->plan[c->sec].nph) {
        c->phrase = 0;
        if (++c->sec >= c->nsec)
            next_stage(c);
    }
}


void comp_mangalam(comp_t *c)
{
    if (c->form)                                  /* (the concert cut short: the knobs' tala and pace) */
        c->cfg = c->ask, c->form = CF_NONE;
    c->cfg.raga = RAGA_MADHYAMAVATI;
    c->cfg.stage = CS_KRITI;                      /* (the kriti's form, cut to the mangalam's items) */
    c->cfg.kalam = c->cfg.kalam < COMP_MG_KALAM ? c->cfg.kalam : COMP_MG_KALAM;
    c->mangalam = 1, c->done = 0;
    c->qh = c->qn = 0;
    c->en = 0, c->vturn = 0, c->ech_end = 0;
    c->now += (uint32_t)comp_ticks(c->cfg.kalam, 1500);   /* a breath before it */
    begin(c, CS_KRITI);
}

void comp_evening(const comp_t *c, comp_evening_t *e)
{
    e->vsung = c->vsung, e->vlast = c->vlast;
    for (int i = 0; i < RAGA_N; i++) e->heard[i] = c->heard[i];
    for (int i = 0; i < COMP_SET; i++) e->set[i] = c->set[i];
}

void comp_fresh(comp_t *c, const comp_evening_t *e)
{
    uint8_t *b = (uint8_t *)c;
    for (unsigned i = 0; i < sizeof *c; i++) b[i] = 0;
    c->vsung = e->vsung, c->vlast = e->vlast;
    for (int i = 0; i < RAGA_N; i++) c->heard[i] = e->heard[i];
    for (int i = 0; i < COMP_SET; i++) c->set[i] = e->set[i];
    comp_init(c, 1);                      /* (never without its random numbers: pick_tala would draw one tala for ever) */
}

void comp_init(comp_t *c, uint32_t seed)
{
    comp_cfg_t d = {CS_AUTO, 4, 0, 70, 50};
    c->rng = seed * 2654435761u ^ 0x5EED1234u;
    if (!c->rng)
        c->rng = 1;
    c->now = 0;
    c->piece = 0;
    c->user_on = 0;
    c->form = CF_NONE;
    c->qh = c->qn = 0;
    c->qmax = c->acc = c->temple = c->duo = c->morsing = c->muted = c->fluid = c->sung = c->mangalam = c->done = c->bare = 0;
    c->vrng = seed * 0x9E3779B1u ^ 0xA5C0FFEEu;
    if (!c->vrng)
        c->vrng = 1;
    c->en = c->emax = 0, c->vturn = 0, c->ech_end = c->ll_end = 0, c->ll_L = 0;
    c->kr_at = 0xFFFFFFFFu;
    c->cfg = d;
    begin(c, CS_ALAPANA);
}

void comp_voice(comp_t *c, int voice) { c->sung = vx_singer(voice); c->fluid = voice == VX_FLUTE || voice == VX_VIOLIN || vx_singer(voice) || voice == VX_SAX || voice == VX_CHITRAVINA ||
    voice == VX_ELECTRIC || voice == VX_VIOLA || voice == VX_SLIDE || voice == VX_FUSION || voice == VX_SYNTH; }

void comp_accompany(comp_t *c, int on)   /* (the violin, or the second nadaswaram, joins or leaves: no new piece) */
{
    c->morsing = on >> 2 & 1;
    c->muted = on >> 3 & 7;
    on &= 3;
    c->acc = on != 0;
    c->temple = on == 2;
    c->duo = on == 3;
    if (c->duo || c->temple)
        c->muted |= 1 << TL_KANJIRA;      /* (no kanjira; the talam takes no solo) */
}

int comp_config(comp_t *c, const comp_cfg_t *in)
{
    comp_cfg_t n;
    int restart;
    n.stage = clampi(in->stage, 0, CS_CONCERT_RGM);
    n.raga = clampi(in->raga, 0, RAGA_N - 1);
    n.tala = clampi(in->tala, 0, TALA_N - 1);
    n.kalam = clampi(in->kalam, 40, 120);
    n.gamaka = clampi(in->gamaka, 0, 100);
    if (c->form && n.stage >= CS_CONCERT && n.raga == c->ask.raga) {   /* the concert goes on: its pace, its depth; the
                                                   * main piece's tala, where it is still to come */
        int i;
        for (i = c->si + 1; i < c->nset; i++)
            if (c->set[i].form == CF_MAIN)
                c->set[i].tala = (uint8_t)n.tala;
        if (c->form == CF_MAIN && (c->stage == CS_ALAPANA || c->stage == CS_TANAM) && n.tala != c->cfg.tala) {
            comp_ev_t e = {0};                    /* the main piece's kriti or pallavi is still to come: in this tala */
            c->cfg.tala = n.tala, c->set[c->si].tala = (uint8_t)n.tala;
            e.at = c->now, e.dur = 1, e.kind = EV_TALA, e.stage = (uint8_t)c->stage, e.depth = (uint8_t)n.tala;
            e.piece = c->piece, e.prev = e.next = RAGA_NONE;
            push(c, &e);
        }
        c->ask = n;
        c->cfg.kalam = comp_pace(n.kalam, c->form, c->set[c->si].pct);
        c->cfg.gamaka = n.gamaka;
        return 0;
    }
    if (n.stage >= CS_CONCERT) {
        int i = 0, on = c->form != CF_NONE, last = c->vlast;
        uint64_t sung = c->vsung;
        c->cfg = c->ask = n;
        c->qh = c->qn = 0;
        c->en = 0, c->vturn = 0, c->ech_end = 0;
        plan_concert(c);
        if (on) {                                 /* the raga knob in a concert: that raga at once, its main piece */
            c->vsung = sung, c->vlast = (uint8_t)last;   /* (the new plan's varnam is not sung) */
            while (c->set[i].form != CF_MAIN)
                i++;
        }
        concert_item(c, i);
        return 1;
    }
    if (c->form)                                  /* (out of the concert: always afresh) */
        c->form = CF_NONE, c->mangalam = 0, c->cfg.stage = -1;
    restart = n.stage != c->cfg.stage || n.raga != c->cfg.raga ||
              (n.tala != c->cfg.tala && (c->stage == CS_KRITI || c->stage == CS_SWARAM || c->stage == CS_PALLAVI));
    c->cfg = n;
    if (restart) {
        c->qh = c->qn = 0;
        c->en = 0, c->vturn = 0, c->ech_end = 0;
        begin(c, n.stage == CS_AUTO ? CS_ALAPANA : n.stage);
    }
    return restart;
}

/* the moves from a swara the player may stop on. Four ragas leave mandra Pa only through the Ma below the register:
 * that one step is let out of it, for there is no other */
static int vleave(const comp_t *c, int L, int lo, int hi, int8_t *out)
{
    int n = vmoves(c, L, lo, hi, out);
    return n ? n : vmoves(c, L, RAGA_LMIN(G(c)), hi, out);
}

/* the vakra raga's answer: the motif as played (L[0..n-1]), restated a step on (twice for a short motif) with each
 * swara the raga's move nearest the motif's own interval, then the fewest moves to the nearest nyasa, held */
static int vdevelop(comp_t *c, int8_t *L, uint8_t *acc, uint8_t *d, int n, int mn, int mx, int lo, int hi)
{
    const raga_t *g = G(c);
    raga_reach_t R;
    int8_t mv[RAGA_NMOVES], path[RAGA_RMAX + 2];
    int m = n, k, i, j, nm, dir, last, end = RAGA_NONE, r, x, w;
    dir = mx + 1 <= hi && (mn - 1 < lo || chance(c, 60)) ? 1 : -1;
    for (k = 1; k <= (n >= 5 ? 1 : 2); k++)
        for (i = 0; i < n; i++) {
            int want = i ? L[m - 1] + (L[i] - L[i - 1]) : L[0] + k * dir, y;
            nm = vleave(c, L[m - 1], lo, hi, mv);
            y = mv[rint_(c, 0, nm - 1)];          /* (every note has a move in the range) */
            for (j = 0; j < nm; j++)
                if ((mv[j] - want) * (mv[j] - want) < (y - want) * (y - want))
                    y = mv[j];
            L[m] = (int8_t)y;
            acc[m] = i == 0;
            d[m++] = (uint8_t)(i == n - 1 ? 2 * PULSE : PULSE);
        }
    last = L[m - 1];                              /* then home: the nearest nyasa (never the last swara again) */
    for (r = 0; end == RAGA_NONE && r <= hi - lo; r++)
        end = nyasa_near(c, last, r, lo > 0 ? lo : 0, hi < g->n ? hi : g->n);
    if (end == RAGA_NONE)
        end = 0;
    raga_reach(g, end, &R);
    nm = vleave(c, last, lo, hi, mv);
    x = mv[0];
    for (j = 1; j < nm; j++)                      /* (the move nearest home) */
        if (vdist(g, &R, mv[j]) < vdist(g, &R, x))
            x = mv[j];
    w = vdist(g, &R, x) + 1;
    w = w > RAGA_RMAX ? 1 : w;
    vpath(c, path, w, x, end, lo, hi);
    for (i = 0; i < w && m < 64; i++) {
        L[m] = path[i];
        acc[m] = 0;
        d[m++] = (uint8_t)(i == w - 1 ? 4 * PULSE : PULSE);
    }
    return m;
}

int comp_develop(comp_t *c, const int8_t *mo, int n, comp_ev_t *out, int max)
{
    const raga_t *g = G(c);
    int lo = lowest(g), hi = highest(g), mn = 127, mx = -127, i, k, m = 0, dir, last, end, x, w, r;
    int8_t L[64], path[4 * RAGA_MAXN + 2];
    uint8_t d[64], acc[64];
    uint32_t t = 0;
    if (n < 1 || max < 1)
        return 0;
    n = n > 8 ? 8 : n;
    for (i = 0; i < n; i++) {                     /* the motif as played */
        L[m] = (int8_t)clampi(mo[i], lo, hi);
        mn = L[m] < mn ? L[m] : mn;
        mx = L[m] > mx ? L[m] : mx;
        acc[m] = i == 0;
        d[m++] = (uint8_t)(i == n - 1 ? 2 * PULSE : PULSE);
    }
    if (V(c))
        m = vdevelop(c, L, acc, d, n, mn, mx, lo, hi);
    else {
        dir = mx + 1 <= hi && (mn - 1 < lo || chance(c, 60)) ? 1 : -1;   /* sequenced up (or down, near the top) */
        if (L[0] + dir == L[n - 1] && (dir > 0 ? mn - 1 >= lo : mx + 1 <= hi))
            dir = -dir;                               /* (each statement starts on a new swara, not the last one's end) */
        for (k = 1; k <= (n >= 5 ? 1 : 2); k++) {
            if (mn + k * dir < lo || mx + k * dir > hi)
                break;
            for (i = 0; i < n; i++) {
                L[m] = (int8_t)(L[i] + k * dir);
                acc[m] = i == 0;
                d[m++] = (uint8_t)(i == n - 1 ? 2 * PULSE : PULSE);
            }
        }
        last = L[m - 1];                              /* then home: a walk to the nearest nyasa, held */
        end = RAGA_NONE;
        for (r = 0; end == RAGA_NONE && r <= hi - lo; r++)   /* (the nearest: the last swara itself, if a nyasa) */
            end = nyasa_near(c, last, r, lo > 0 ? lo : 0, hi < g->n ? hi : g->n);
        if (end == RAGA_NONE)
            end = 0;
        x = end > last ? last + 1 : end < last ? last - 1 : last + (last < hi ? 1 : -1);   /* (never the last again) */
        w = (x > end ? x - end : end - x) + 1;        /* (step by step: hi - lo + 1 notes at most) */
        swara_path(c, path, w, x, end, lo, hi);
        for (i = 0; i < w && m < 64; i++) {
            L[m] = path[i];
            acc[m] = 0;
            d[m++] = (uint8_t)(i == w - 1 ? 4 * PULSE : PULSE);
        }
    }
    m = m > max ? max : m;
    for (i = 0; i < m; i++) {
        comp_ev_t e = {0};
        e.at = t;
        e.dur = d[i];
        e.kind = EV_NOTE;
        e.stage = (uint8_t)c->stage;
        e.part = PT_ANSWER;
        e.L = L[i];
        e.prev = i ? L[i - 1] : RAGA_NONE;
        e.next = i + 1 < m ? L[i + 1] : RAGA_NONE;
        e.vel = acc[i] ? 104 : 92;
        e.depth = (uint8_t)c->cfg.gamaka;
        e.accent = acc[i];
        e.end = i == m - 1;
        e.piece = c->piece;
        out[i] = e;
        t += d[i];
    }
    return m;
}

void comp_adopt(comp_t *c, const int8_t *L, const uint8_t *d, int n, int raga)
{
    int i;
    n = n < 3 ? 0 : n > COMP_LINE ? COMP_LINE : n;
    for (i = 0; i < n; i++)
        c->user.L[i] = L[i], c->user.d[i] = d[i];
    c->user.n = n;
    c->user_raga = raga;
    c->user_on = c->user_sung = 0;
}

void comp_next(comp_t *c, comp_ev_t *ev)  /* in time: the violin's echoes go out among the lead's notes */
{
    for (;;) {
        while (!c->qn && !c->done)
            generate(c);
        if (!c->qn) {                             /* the mangalam over: the end, once its Sa has rung 2 s */
            comp_ev_t z = {0};
            z.at = c->now + (uint32_t)comp_ticks(c->cfg.kalam, 2000);
            z.dur = 1;
            z.kind = EV_END;
            z.stage = CS_KRITI;
            z.part = PT_CLOSE;
            z.piece = c->piece;
            *ev = z;
            return;
        }
        if (c->en && c->ech[0].at < c->q[c->qh].at) {
            comp_ev_t e = c->ech[0];
            int i;
            for (i = 1; i < c->en; i++)
                c->ech[i - 1] = c->ech[i];
            c->en--;
            if (!c->acc || (c->ll_end > e.at && c->ll_L == e.L))
                continue;                         /* (the lead on that swara now: no unison in an echo) */
            *ev = e;
            return;
        }
        *ev = c->q[c->qh];
        c->qh = (c->qh + 1) % COMP_Q;
        c->qn--;
        if (ev->kind == EV_NOTE && !ev->acc)
            c->ll_end = ev->at + ev->dur, c->ll_L = ev->L;
        return;
    }
}
