/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by cm.c. A song: the settings a piece began with and all the player did since, small enough for a few
 * flash sectors. Played back, the composer makes the same music again and the moves come where they came.
 *
 * The composer runs in the main loop, ahead of the sound, so when a knob reached it matters as much as when it turned.
 * The log is therefore two: the moves, written by the render from the front, each at its own block of sound; and what the
 * composer was given, written by the main loop from the back, each after how many of its events. Neither waits for the
 * other played back, however busy the processor. A pause or a lesson takes no time.
 *
 * It begins where REC was pressed, in the middle of the music: the render writes down where it is (here), the main loop packs
 * that, the events on their way and the composer itself at the back, before the composer's own log. Played back, all three are
 * put where they were and the music goes on from there.
 *
 * One buffer: the song being recorded, the one recorded, or the one playing. */
enum { S_TONE = CP_NPARAMS, S_VIOLIN, S_MEM, S_PR, S_ON, S_OFF, S_PHRASE, S_SEED, S_CLOSE, S_ANSWER, S_RESET, S_END };   /* (below: a parameter) */
typedef char song_ops_fit[S_END < 32 && sizeof(song_t) <= SONG_BYTES && TN_VOICES * TN_COUNT <= 256 && PR_COUNT <= 256 ? 1 : -1];
#define LOG_ROOM 128                       /* left free: more than one record of either's */
static song_t song SCORE_POOL;
static song_head_t mine SCORE_POOL;       /* the player's own settings while a song plays */
static struct { int8_t L[CM_LINE]; uint8_t d[CM_LINE]; int n, raga; } your_line;
static mix_now_t your_mix;
static int your_mix_kept;
static uint8_t leaving;                    /* cm_song_back called, the render still at the song: the composer rests */
static comp_evening_t evening SCORE_POOL;  /* what was sung before the song */
static uint8_t evening_kept;
static struct {                            /* the render, where REC was pressed */
    uint32_t tick, toff, g0, sub, strikes, acc_strikes, ml_rng, ans_t0, ans_due, ev_sum, rq, evr;
    uint32_t seed, motif_at[17];
    float tfrac, tp_left, phr_dyn, phr_wait;
    struct sung_at sung;
    struct kept_line kept;                 /* (the main loop's) */
    struct lead_position ln;
    struct bow_position an;
    struct delayed_bow apend[4];
    comp_ev_t ans[NANS];
    int16_t ml_ph, tp_next, apn, nheld, ans_n, ans_i, phr_n, phr_i, handed;
    int16_t events, nn, p_sub;             /* the main loop's: the events on their way, the answer's notes, the composer's own count */
    int16_t nmotif;
    int8_t held[NHELD], phr_L[RAGA_MAXPH], motif[16];
    uint8_t item, form, raga, tala, pct, closing, pphase, line_due, stage, solo, second, syl;
} here SCORE_POOL;
static struct {
    volatile uint8_t mode, loose, full, ask, wait;   /* CM_SONG_*; ask: REC, not begun yet; wait: a song's composer not put back yet; loose: the player turned the music itself, the composer goes its own way */
    volatile uint8_t resets;               /* S_RESET due: the sound waits for the piece .want */
    uint8_t own, want;                     /* own: a move of the song's now */
    volatile uint32_t serial, over;
    uint32_t at, last, next, rq0, arq0;   /* blocks since the start; the last record's; the next one's, after it */
    int rd;
    volatile int n, m, whole;              /* the log's bytes: front, back; the back's whole records */
    float part;
    uint8_t tone[TN_VOICES][TN_COUNT], violin[2];
    int16_t par[CP_NPARAMS], pr[PR_COUNT];
} sg;

/* ---- the moves (the render) */
static void log_byte(int v) { song.log[sg.n] = (uint8_t)v; sg.n = sg.n + 1; }
static uint32_t tk_serial;                 /* the song the main loop is at */
static void song_mark(void)                /* the song ends here */
{
    sg.ask = 0;
    if (sg.mode != CM_SONG_ROLL) return;
    song.h.n = (uint16_t)sg.n, song.h.m = (uint16_t)sg.whole, song.h.blocks = sg.at;
    sg.mode = tk_serial == sg.serial && sg.at ? CM_SONG_READY : CM_SONG_OFF;      /* (ended before it began: none) */
}
static int log_op(int op)                  /* 0: no room, the song ends here */
{
    uint32_t dt = sg.at - sg.last;
    if (sg.full || SONG_LOG - sg.n - sg.m < LOG_ROOM) {
        song_mark();
        sg.full = 1;
        return 0;
    }
    sg.last = sg.at;
    log_byte(op | (int)(dt < 7 ? dt : 7) << 5);
    if (dt >= 7) {
        while (dt > 127) log_byte((int)(dt & 127) | 128), dt >>= 7;
        log_byte((int)dt);
    }
    return 1;
}
static int song_op(int *i, uint32_t *dt)   /* the record at *i: its op and time; *i at what follows */
{
    if (*i >= song.h.n) return S_END;
    int c = song.log[(*i)++];
    *dt = (uint32_t)c >> 5;
    if (*dt == 7) {
        *dt = 0;
        for (int k = 0; *i < song.h.n && k < 28; k += 7) {
            uint8_t b = song.log[(*i)++];
            *dt |= (uint32_t)(b & 127) << k;
            if (b < 128) break;
        }
    }
    return c & 31;
}
static void song_diff(void)                /* the knobs, FX and drone settings changed since the last look */
{
    if (sg.mode != CM_SONG_ROLL || page != CM_CONCERT) return;
    for (int p = 0; p < CP_NPARAMS; p++)
        if (par[p] != sg.par[p] && log_op(p)) log_byte(sg.par[p] = par[p]);
    for (int r = 0; r < TN_VOICES; r++)
        for (int k = 0; k < TN_COUNT; k++)
            if (tone[r][k] != sg.tone[r][k] && log_op(S_TONE)) log_byte(r * TN_COUNT + k), log_byte(sg.tone[r][k] = tone[r][k]);
    for (int i = 0; i < 2; i++)
        if (violin_level[i] != sg.violin[i] && log_op(S_VIOLIN)) log_byte(i << 7 | (sg.violin[i] = violin_level[i]));
    for (int i = 0; i < PR_COUNT; i++)
        if (practice.v[i] != sg.pr[i] && log_op(S_PR)) sg.pr[i] = practice.v[i], log_byte(i), log_byte(sg.pr[i] & 255), log_byte(sg.pr[i] >> 8 & 255);
}
static void song_note(int op, int a, int bytes)      /* a key, a phrase, a new piece, the close: after the knobs turned before it */
{
    if (sg.mode != CM_SONG_ROLL || page != CM_CONCERT) return;
    song_diff();
    if (!log_op(op)) return;
    if (bytes > 0) log_byte(a & 255);
    if (bytes > 1) log_byte(a >> 8 & 255);
}

static void song_begin(void)               /* the log's clock */
{
    sg.at = sg.last = 0, sg.part = 0, sg.full = sg.loose = sg.resets = sg.own = sg.ask = 0;
    sg.rq0 = req.rq, sg.arq0 = req.arq;
    sg.serial++;
    for (int p = 0; p < CP_NPARAMS; p++) sg.par[p] = par[p];
}
static void song_here(void)                /* REC: from this block on, once the composer has all that was asked of it */
{
    if (!sg.ask || idling || !playing || page != CM_CONCERT || cfg_dirty || p_rq != req.rq || p_cs != req.cs || p_arq != req.arq ||
        p_mg != req.mg || p_urq != req.urq) return;
    song_begin();
    song_keep(&song.h);
    for (int r = 0; r < TN_VOICES; r++) for (int k = 0; k < TN_COUNT; k++) sg.tone[r][k] = tone[r][k];
    for (int i = 0; i < 2; i++) sg.violin[i] = violin_level[i];
    for (int i = 0; i < PR_COUNT; i++) sg.pr[i] = practice.v[i];
    sg.n = sg.m = sg.whole = 0;
    here.tick = tick, here.toff = toff, here.g0 = cur_g0, here.sub = cur_tag & 0xFFu, here.tfrac = tfrac, here.rq = req.rq, here.evr = evq_r;
    here.strikes = strikes, here.acc_strikes = acc_strikes, here.phr_dyn = phr_dyn;
    here.ml_rng = ml_rng, here.ml_ph = (int16_t)ml_ph, here.tp_next = (int16_t)tp_next, here.tp_left = tp_left;
    here.ln = ln, here.an = an, here.apn = (int16_t)apn, here.handed = (int16_t)handed;
    for (int i = 0; i < 4; i++) here.apend[i] = apend[i];
    here.ans_n = (int16_t)ans_n, here.ans_i = (int16_t)ans_i, here.ans_t0 = ans_t0, here.ans_due = ans_due;
    here.line_due = (uint8_t)(ans_due && nmotif >= 3 && line_stage());
    for (int i = 0; i < NANS; i++) here.ans[i] = ans[i];
    here.seed = req.seed, here.sung = sung_at, here.nmotif = (int16_t)nmotif;
    for (int i = 0; i < 17; i++) here.motif_at[i] = motif_at[i];
    for (int i = 0; i < 16; i++) here.motif[i] = motif[i];
    here.nheld = (int16_t)nheld;
    for (int i = 0; i < NHELD; i++) here.held[i] = held[i];
    here.phr_n = (int16_t)phr_n, here.phr_i = (int16_t)phr_i, here.phr_wait = phr_wait;
    for (int i = 0; i < RAGA_MAXPH; i++) here.phr_L[i] = phr_L[i];
    here.item = now_.item, here.form = now_.form, here.raga = now_.raga, here.tala = now_.tala, here.pct = now_.pct;
    here.closing = closing, here.pphase = pphase;
    here.stage = pub.stage, here.solo = pub.solo, here.second = pub.second, here.syl = pub.syl, here.ev_sum = pub.ev_sum;
    sg.mode = CM_SONG_ROLL;
    if (!async) song_loop();               /* (the host) */
}
static void song_from(void)                /* the song's PLAY: the render where it was, its notes sounding again */
{
    now_.item = here.item, now_.form = here.form, now_.raga = here.raga, now_.tala = here.tala, now_.pct = here.pct;
    closing = here.closing;
    song_set(&song.h);
    song_begin();
    sg.rd = 0, sg.next = song.h.blocks;
    song_op(&sg.rd, &sg.next);
    sg.rd = 0;
    sg.wait = 1;
    playing = 1, sung_at = here.sung, nmotif = here.nmotif;
    for (int i = 0; i < 17; i++) motif_at[i] = here.motif_at[i];
    for (int i = 0; i < 16; i++) motif[i] = here.motif[i];
    tick = here.tick, toff = here.toff, cur_g0 = here.g0, cur_tag = req.rq << 8 | here.sub, tfrac = here.tfrac;
    clock_v = (int32_t)(tick - toff), evq_r = evq_w;
    strikes = here.strikes, acc_strikes = here.acc_strikes, phr_dyn = here.phr_dyn;
    ml_rng = here.ml_rng, ml_ph = here.ml_ph, tp_next = here.tp_next, tp_left = here.tp_left;
    lead_stop(), acc_stop();
    ln = here.ln, an = here.an, apn = here.apn, handed = here.handed;
    for (int i = 0; i < 4; i++) apend[i] = here.apend[i];
    ans_n = here.ans_n, ans_i = here.ans_i, ans_t0 = here.ans_t0, ans_due = here.ans_due, line_due = here.line_due;
    for (int i = 0; i < NANS; i++) ans[i] = here.ans[i];
    nheld = here.nheld;
    for (int i = 0; i < NHELD; i++) held[i] = here.held[i];
    phr_n = here.phr_n, phr_i = here.phr_i, phr_wait = here.phr_wait, phr_heard = 0;
    for (int i = 0; i < RAGA_MAXPH; i++) phr_L[i] = here.phr_L[i];
    pphase = here.pphase;
    pub.stage = here.stage, pub.solo = here.solo, pub.second = here.second, pub.syl = here.syl, pub.ev_sum = here.ev_sum;
    sg.mode = CM_SONG_PLAY;
    if (!async) song_loop();
    revoice();
}
static void song_stop(void)                /* the music has stopped */
{
    song_mark();
    if (sg.mode == CM_SONG_PLAY) {
        sg.mode = CM_SONG_OFF, sg.wait = sg.resets = sg.loose = 0;
        nheld = phr_n = phr_i = 0;         /* (keys the song held; a finger down is let go with them) */
        if (ln.src == LS_KEYS) lead_stop();
        sg.over++;
    }
}
static int song_exact(void) { return async && sg.mode == CM_SONG_PLAY && !sg.loose; }
/* Does a key now end what the lead was about to answer? Not one played over a song. Does the lead listen, to answer or to
 * take up the line? A song has its answers in the log. */
static int counts(void) { return sg.mode != CM_SONG_PLAY || sg.own || sg.loose; }
static int listens(void) { return counts() && !song_exact(); }

static void song_moves(void)               /* the song's moves due now, as if by the player */
{
    if (sg.mode != CM_SONG_PLAY || sg.wait || page != CM_CONCERT) return;
    if (sg.loose) sg.resets = 0;
    while (sg.at - sg.last >= sg.next && !sg.resets) {
        uint32_t dt = 0;
        int i = sg.rd, op = song_op(&i, &dt), left = song.h.n - i;
        const uint8_t *b = song.log + i;
        int n = op == S_CLOSE || op == S_END ? 0 : op == S_PR ? 3 : op == S_TONE || op == S_SEED ? 2 : 1;
        if (op >= S_END || n > left) { music_stop(); return; }
        sg.last += dt;
        sg.own = 1;
        if (op < CP_NPARAMS) {
            do_set(op, b[0]);
            sg.par[op] = par_ui[op] = par[op];
        } else if (op == S_TONE) {
            if (b[0] < TN_VOICES * TN_COUNT && b[1] <= 100) tone[b[0] / TN_COUNT][b[0] % TN_COUNT] = b[1], tone_dirty = 1;
        } else if (op == S_VIOLIN) violin_level[b[0] >> 7] = (uint8_t)clampi(b[0] & 127, 0, 100), tone_dirty = 1;
        else if (op == S_MEM) mem_ui = clampi(b[0], 0, MEM_N - 1), memory(mem_ui);
        else if (op == S_PR) pr_set(b[0], (int16_t)(b[1] | b[2] << 8));
        else if (op == S_ON || op == S_OFF) key((int8_t)b[0], op == S_ON);
        else if (op == S_PHRASE) phrase_start(b[0] < RAGA_NPRAY + 2 ? b[0] : 0);
        else if (op == S_SEED) piece_afresh(b[0] | b[1] << 8);
        else if (op == S_CLOSE) close_ask();
        else if (op == S_ANSWER) { if (song_exact()) answer_ask(b[0]); }
        else if (op == S_RESET && song_exact()) sg.want = b[0], sg.resets = 1;
        sg.own = 0;
        sg.rd = i += n;
        sg.next = song.h.blocks - sg.last;
        song_op(&i, &sg.next);
    }
    if (tone_dirty) apply_tone();
    if (cfg_dirty) music_config();
}
static void song_time(void)                /* one block of music has sounded */
{
    if (sg.mode == CM_SONG_ROLL) {
        sg.at++;
        if (sg.full) song_mark();
    } else if (sg.mode == CM_SONG_PLAY && !sg.resets) {
        if (par[CP_KALAM] == sg.par[CP_KALAM]) sg.at++;
        else                               /* (at the player's own pace: the moves keep their place in the music) */
            for (sg.part += (float)kalam_now() / (float)kalam_of(sg.par[CP_KALAM]); sg.part >= 1.0f; sg.part -= 1.0f) sg.at++;
    }
}

/* ---- what the composer is given (the main loop); the back of the log, its first byte the last */
static uint32_t tk_at, tk_seed, made0;
static int tk_rd;                          /* read to here */
static uint32_t tk_rq, tk_arq;             /* the pieces and the answers taken, of those the render has asked for since the start */
static uint8_t tk_v[G_N];
static uint8_t tk_all;                     /* the first record: every setting is in it */
static uint32_t line_ver, line_seen;       /* cm_line_set's calls; the last in the log */

static void back(int v) { song.log[SONG_LOG - 1 - sg.m] = (uint8_t)v; sg.m = sg.m + 1; }
static void song_took(const ask_t *a)      /* the composer is about to be given a */
{
    int i, mask = 0, what = a->what;
    if (!async || sg.mode != CM_SONG_ROLL || sg.full) return;
    if (!tk_all) {
        tk_all = 1, line_seen = line_ver - 1u;
        for (i = 0; i < G_N; i++) tk_v[i] = (uint8_t)~a->v[i];
    }
    for (i = 0; i < G_N; i++) mask |= (a->v[i] != tk_v[i]) << i;
    if (line_ver != line_seen) what |= A_KEPT;
    if (!what && !mask) return;
    if (SONG_LOG - sg.n - sg.m < LOG_ROOM - 16) { sg.full = 1; return; }
    line_seen = line_ver;
    uint32_t d = made - made0 - tk_at;
    tk_at += d;
    while (d > 127) back((int)(d & 127) | 128), d >>= 7;
    back((int)d), back(mask), back(what);
    for (i = 0; i < G_N; i++) if (mask >> i & 1) back(tk_v[i] = a->v[i]);
    if (what & A_PIECE) {
        back((int)(p_rq - sg.rq0));
        for (i = 0; i < 32; i += 8) back((int)(a->seed >> i & 255));
    }
    if (what & A_ANSWER) {
        int n = clampi(a->nm, 0, 8);
        back((int)(p_arq - sg.arq0)), back(n);
        for (i = 0; i < n; i++) back(a->mo[i]);
    }
    if (what & A_LINE) {
        back(a->un), back(a->unow), back(a->uraga);
        for (i = 0; i < a->un; i++) back(a->uL[i]), back(a->ud[i]);
    }
    if (what & A_KEPT) {
        back(kept.n), back(kept.fresh), back(kept.raga);
        for (i = 0; i < kept.n; i++) back(kept.L[i]), back(kept.d[i]);
    }
    sg.whole = sg.m;
}
static int from_back(int *i) { return *i < song.h.m ? song.log[SONG_LOG - 1 - (*i)++] : 0; }
/* Something as it is in memory, small: each byte against the one an event before it, the runs of the same left out.
 * c < 128: c + 1 bytes follow; else c - 127 that did not change. */
#define PACK_BACK ((int)sizeof(comp_ev_t))
static void pack(const void *from, int len)
{
    const uint8_t *b = from;
#define NEW(i) ((uint8_t)(b[i] ^ ((i) < PACK_BACK ? 0 : b[(i) - PACK_BACK])))
    for (int i = 0, k; i < len; i += k) {
        int same = NEW(i) == 0;
        for (k = 1; i + k < len && k < 128 && (NEW(i + k) == 0) == same; k++) ;
        if (SONG_LOG - sg.n - sg.m < 2 * LOG_ROOM + k) { sg.full = 1; return; }
        back(same ? 127 + k : k - 1);
        if (!same) for (int j = 0; j < k; j++) back(NEW(i + j));
    }
#undef NEW
}
static int unpack(void *to, int len, int *at)      /* 0: not that */
{
    uint8_t *b = to;
    for (int i = 0; i < len; ) {
        int c = from_back(at), k = c < 128 ? c + 1 : c - 127;
        if (k > len - i || *at > song.h.m) return 0;
        for (; k; k--, i++) b[i] = (uint8_t)((c < 128 ? from_back(at) : 0) ^ (i < PACK_BACK ? 0 : b[i - PACK_BACK]));
    }
    return 1;
}
static uint32_t song_sum(int len)          /* of what is packed: put back wrongly it would be a composer gone mad */
{
    uint32_t s = 2166136261u;
    for (int i = 0; i < len; i++) s = (s ^ song.log[SONG_LOG - 1 - i]) * 16777619u;
    return s;
}
static void song_pack(void)                /* cm_idle, first of all: REC has begun, the composer has done nothing since */
{
    uint32_t w = evq_w;
    here.events = (int16_t)(w - here.evr), here.nn = (int16_t)ans_nn, here.p_sub = (int16_t)(p_sub & 0xFFu), here.kept = kept;
    for (int i = comp.qn; i < COMP_Q; i++) comp.q[(comp.qh + i) % COMP_Q] = (comp_ev_t){0};      /* (what is over takes no room) */
    for (int i = comp.nbn; i < COMP_NB; i++) comp.nb[i] = (comp_ev_t){0};
    for (int i = comp.en; i < COMP_ECH; i++) comp.ech[i] = (comp_ev_t){0};
    pack(&here, sizeof here);
    for (int i = 0; i < here.events; i++) pack(&evq[(here.evr + (uint32_t)i) % EVQ], sizeof evq[0]);
    pack(ans_nx, sizeof ans_nx);
    pack(&comp, sizeof comp);
    song.h.packed = (uint16_t)sg.m, song.h.sum = song_sum(sg.m);
    tk_at = 0, tk_all = 0, made0 = made;
    sg.whole = sg.m;
    CM_BAR();
    if (!sg.full) tk_serial = sg.serial;
}
static void song_swap(int in);
static void song_open(void)                /* cm_idle: a song begins, the composer as it was */
{
    int at = 0;
    song_swap(1);
    unpack(&here, sizeof here, &at);       /* (as cm_song_play did: to what follows) */
    for (int i = 0; i < here.events; i++) {
        uint32_t w = evq_w, k = w % EVQ;
        unpack(&evq[k], sizeof evq[0], &at);
        evq[k].tag = (sg.rq0 + (evq[k].tag >> 8) - here.rq) << 8 | (evq[k].tag & 0xFFu);
        CM_BAR();
        evq_w = w + 1u;
    }
    unpack(ans_nx, sizeof ans_nx, &at);
    unpack(&comp, sizeof comp, &at);
    ans_nn = here.nn, ans_ok = p_arq = sg.arq0, p_rq = sg.rq0, p_sub = (uint32_t)here.p_sub;
    p_cs = req.cs, p_urq = req.urq, p_mg = req.mg, tk_seed = here.seed, kept = here.kept;
    tk_serial = sg.serial, tk_at = 0, tk_rd = song.h.packed, tk_rq = tk_arq = 0, made0 = made;
    CM_BAR();
    sg.wait = 0;
}
static int song_give(void)                 /* what the composer was given at this event. 0: the piece or the answer is not asked for yet */
{
    ask_t a = {0};
    uint32_t d;
    int i, k, r;
    while (tk_rd < song.h.m) {
        r = tk_rd, d = 0;
        for (k = 0; k < 28; k += 7) {
            i = from_back(&r);
            d |= (uint32_t)(i & 127) << k;
            if (i < 128) break;
        }
        if (made - made0 < tk_at + d) return 1;
        int mask = from_back(&r);
        a.what = (uint8_t)from_back(&r);
        int q = r;                         /* (asked for yet? before anything is taken) */
        for (i = 0; i < G_N; i++) q += mask >> i & 1;
        if (a.what & A_PIECE && req.rq - sg.rq0 < tk_rq + (uint8_t)((uint32_t)from_back(&q) - tk_rq)) return 0;
        if (a.what & A_PIECE) q += 4;
        if (a.what & A_ANSWER && req.arq - sg.arq0 < tk_arq + (uint8_t)((uint32_t)from_back(&q) - tk_arq)) return 0;
        for (i = 0; i < G_N; i++) if (mask >> i & 1) tk_v[i] = (uint8_t)from_back(&r);
        for (i = 0; i < G_N; i++) a.v[i] = tk_v[i];
        uint32_t rq = tk_rq, arq = tk_arq; /* (counted in a byte: how many since the last) */
        if (a.what & A_PIECE) rq += (uint8_t)((uint32_t)from_back(&r) - rq);
        if (a.what & A_PIECE) for (tk_seed = 0, i = 0; i < 32; i += 8) tk_seed |= (uint32_t)from_back(&r) << i;
        a.seed = tk_seed;
        if (a.what & A_ANSWER) arq += (uint8_t)((uint32_t)from_back(&r) - arq);
        if (a.what & A_ANSWER) for (a.nm = clampi(from_back(&r), 0, 8), i = 0; i < a.nm; i++) a.mo[i] = (int8_t)from_back(&r);
        if (a.what & A_LINE) {
            a.un = clampi(from_back(&r), 0, CM_LINE), a.unow = from_back(&r), a.uraga = from_back(&r);
            for (i = 0; i < a.un; i++) a.uL[i] = (int8_t)from_back(&r), a.ud[i] = (uint8_t)from_back(&r);
        }
        if (a.what & A_KEPT) {
            kept.n = clampi(from_back(&r), 0, CM_LINE), kept.fresh = from_back(&r) & 1, i = from_back(&r);
            kept.raga = i == 255 ? -1 : i;
            for (i = 0; i < kept.n; i++) kept.L[i] = (int8_t)from_back(&r), kept.d[i] = (uint8_t)from_back(&r);
        }
        tk_rd = r, tk_at += d;
        tk_rq = rq, tk_arq = arq;
        p_rq = sg.rq0 + rq, p_arq = sg.arq0 + arq;
        give(&a);
    }
    return 1;
}
static void song_swap(int in)              /* the evening's memory of what was sung: the song's, or the player's again */
{
    if (!in && !evening_kept) return;
    if (in && !evening_kept) comp_evening(&comp, &evening);      /* (a song again at once: the player's is kept already) */
    evening_kept = (uint8_t)in;
    if (in) return;
    comp_fresh(&comp, &evening);
    p_cs = req.cs;                /* (what was asked for over the song ended with it: no concert is planned for it) */
}
static void song_loose(void)               /* the player has turned the music itself: the composer hears the render again, from here */
{
    static uint32_t was;
    if (sg.mode != CM_SONG_PLAY || was == sg.serial) return;
    was = sg.serial;
    p_urq = req.urq;                       /* (no line was asked for over a song) */
    p_mg = req.mg - (closing == 1);        /* (a mangalam asked for, not sounding yet) */
    p_cs = req.cs - 1u;
}
static void song_loop(void)                /* cm_idle: a song begun, by REC or by PLAY? */
{
    if (tk_serial == sg.serial) return;
    if (sg.mode == CM_SONG_ROLL) song_pack();
    else if (sg.mode == CM_SONG_PLAY && !leaving) song_open();
}
static void song_compose(void)             /* cm_idle, a song playing as it was */
{
    if (leaving) return;
    while (song_give() && playing && evq_w - evq_r < EVQ) {
        uint32_t w = evq_w;
        int late = sg.resets || req.rq != p_rq || req.arq != p_arq;      /* (asked for already: on to where it was given) */
        if (!late && w != evq_r && evq[(w - 1u) % EVQ].tag == (p_rq << 8 | (p_sub & 0xFFu)) && (int32_t)evq[(w - 1u) % EVQ].e.at > clock_v + LOOK)
            break;
        produce();
    }
}

/* ---- the app's */
song_t *cm_song(void) { return &song; }
void cm_song_rec(void)                     /* (what was recorded before is gone) */
{
    if (sg.mode == CM_SONG_ROLL || sg.mode == CM_SONG_PLAY) return;
    sg.mode = CM_SONG_OFF, sg.full = 0, sg.at = 0, sg.n = sg.m = 0;
    song.h.blocks = 0;
    post(C_REC, 0, 0);
}
void cm_song_mark(void) { post(C_MARK, 0, 0); }
void cm_song_state(cm_song_t *s)
{
    s->mode = sg.mode, s->full = sg.full, s->over = sg.over;
    s->used = (uint8_t)((sg.n + sg.m) * 100 / (SONG_LOG - LOG_ROOM));
    s->secs = (sg.mode == CM_SONG_ROLL || sg.mode == CM_SONG_PLAY ? sg.at : song.h.blocks) / (uint32_t)(VX_SR / VX_BLOCK);
    s->total = song.h.blocks / (uint32_t)(VX_SR / VX_BLOCK);
}
int cm_song_play(void)                     /* the song in the buffer; 0: it plays */
{
    if (song.h.magic != SONG_MAGIC || song.h.n + song.h.m > SONG_LOG || playing || sg.mode == CM_SONG_ROLL) return -1;
    int at = 0;
    if (song.h.packed > song.h.m || song_sum(song.h.packed) != song.h.sum || !unpack(&here, sizeof here, &at)) return -1;
    song_keep(&mine);
    for (int p = 0; p < CP_NPARAMS; p++) mine.par[p] = par_ui[p];
    mine.mem = (uint8_t)mem_ui;
    your_line.raga = par_ui[CP_RAGA];
    your_line.n = cm_line_get(your_line.raga, your_line.L, your_line.d);
    your_mix = yours, your_mix_kept = yours_kept;
    /* what the app shows and turns is the song's from here: a knob turned before the render begins it counts */
    for (int p = 0; p < CP_NPARAMS; p++)
        par_ui[p] = (int16_t)(p == CP_VOICE ? voice_ok(song.h.par[p]) : clampi(song.h.par[p], PARAMS[p].lo, PARAMS[p].hi));
    for (int r = 0; r < TN_VOICES; r++) for (int k = 0; k < TN_COUNT; k++) tone[r][k] = (uint8_t)clampi(song.h.tone[r][k], 0, 100);
    for (int i = 0; i < 2; i++) violin_level[i] = (uint8_t)clampi(song.h.violin[i], 0, 100);
    for (int i = 0; i < PR_COUNT; i++) pr_set(i, song.h.pr[i]);
    mem_ui = clampi(song.h.mem, 0, MEM_N - 1);
    leaving = 0;
    post(C_SONG, 0, 0);
    return 0;
}
void cm_song_back(void)                    /* it is over: the player's own settings again */
{
    leaving = 1;
    yours = your_mix, yours_kept = your_mix_kept;
    for (int p = 0; p < CP_NPARAMS; p++) cm_set(p, mine.par[p]);
    for (int r = 0; r < TN_VOICES; r++) for (int k = 0; k < TN_COUNT; k++) tone[r][k] = mine.tone[r][k];
    for (int i = 0; i < 2; i++) violin_level[i] = mine.violin[i];
    tone_dirty = 1;
    for (int i = 0; i < PR_COUNT; i++) pr_set(i, mine.pr[i]);
    cm_memory(mine.mem);
    cm_line_set(your_line.raga, your_line.L, your_line.d, your_line.n);
}
