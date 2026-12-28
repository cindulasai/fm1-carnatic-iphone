/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by cm.c. A song: the settings a piece began with and all the player did since, small enough for a few
 * flash sectors. Played back, the composer makes the same music again and the moves come where they came.
 *
 * The composer runs in the main loop, ahead of the sound, so when a knob reached it matters as much as when it turned.
 * The log is therefore two: the moves, written by the render from the front, each at its own block of sound; and what the
 * composer was given, written by the main loop from the back, each after how many of its events. Neither waits for the
 * other played back, however busy the processor. A pause or a lesson takes no time.
 *
 * One buffer: the log rolls from every PLAY (a song is that log up to a mark), or holds the song playing. */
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
static struct {
    volatile uint8_t mode, loose, full, marked;   /* CM_SONG_*; loose: the player turned the music itself, the composer goes its own way */
    volatile uint8_t resets;               /* S_RESET due: the sound waits for the piece .want */
    uint8_t own, want;                     /* own: a move of the song's now */
    volatile uint32_t serial, over;
    uint32_t at, last, next, rq0, arq0;   /* blocks since the start; the last record's; the next one's, after it */
    int rd;
    volatile int n, m;                     /* the log's bytes: front, back */
    float part;
    uint8_t tone[TN_VOICES][TN_COUNT], violin[2];
    int16_t par[CP_NPARAMS], pr[PR_COUNT];
} sg;

/* ---- the moves (the render) */
static void log_byte(int v) { song.log[sg.n] = (uint8_t)v; sg.n = sg.n + 1; }
static void song_mark(void)
{
    if (sg.marked) return;
    song.h.n = (uint16_t)sg.n, song.h.m = (uint16_t)sg.m, song.h.blocks = sg.at;
    sg.marked = 1;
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

static void song_start(int replay)         /* PLAY, just before the piece is asked for */
{
    sg.at = sg.last = 0, sg.part = 0, sg.full = sg.loose = sg.resets = sg.own = sg.marked = 0;
    sg.rq0 = req.rq, sg.arq0 = req.arq;
    sg.serial++;
    for (int p = 0; p < CP_NPARAMS; p++) sg.par[p] = par[p];
    if (replay) {
        sg.rd = 0, sg.next = song.h.blocks;
        song_op(&sg.rd, &sg.next);
        sg.rd = 0;
        sg.mode = CM_SONG_PLAY;
        return;
    }
    song_keep(&song.h);
    for (int r = 0; r < TN_VOICES; r++) for (int k = 0; k < TN_COUNT; k++) sg.tone[r][k] = tone[r][k];
    for (int i = 0; i < 2; i++) sg.violin[i] = violin_level[i];
    for (int i = 0; i < PR_COUNT; i++) sg.pr[i] = practice.v[i];
    sg.n = sg.m = 0;
    sg.mode = CM_SONG_ROLL;
}
static void song_stop(void)                /* the music has stopped */
{
    if (sg.mode == CM_SONG_ROLL) song_mark(), sg.mode = CM_SONG_READY;
    else if (sg.mode == CM_SONG_PLAY) {
        sg.mode = CM_SONG_OFF;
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
    if (sg.mode != CM_SONG_PLAY || page != CM_CONCERT) return;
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
        if (sg.full) song_mark();
        sg.at++;
    } else if (sg.mode == CM_SONG_PLAY && !sg.resets) {
        if (par[CP_KALAM] == sg.par[CP_KALAM]) sg.at++;
        else                               /* (at the player's own pace: the moves keep their place in the music) */
            for (sg.part += (float)kalam_now() / (float)kalam_of(sg.par[CP_KALAM]); sg.part >= 1.0f; sg.part -= 1.0f) sg.at++;
    }
}

/* ---- what the composer is given (the main loop); the back of the log, its first byte the last */
static uint32_t tk_serial, tk_at, tk_seed, made0;
static int tk_rd;                          /* read to here */
static uint32_t tk_rq, tk_arq;             /* the pieces and the answers taken, of those the render has asked for since the start */
static uint8_t tk_v[G_N];
static uint32_t line_ver, line_seen;       /* cm_line_set's calls; the last in the log */

static void back(int v) { song.log[SONG_LOG - 1 - sg.m] = (uint8_t)v; sg.m = sg.m + 1; }
static void song_took(const ask_t *a)      /* the composer is about to be given a */
{
    int i, mask = 0, what = a->what;
    if (!async || sg.mode != CM_SONG_ROLL || sg.full) return;
    if (tk_serial != sg.serial) {
        if (p_rq == sg.rq0) return;        /* (not the song's piece yet) */
        tk_serial = sg.serial, tk_at = 0, made0 = made;
        line_seen = line_ver - 1u;
        for (i = 0; i < G_N; i++) tk_v[i] = (uint8_t)~a->v[i];
        comp_evening(&comp, &song.h.evening);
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
}
static int from_back(int *i) { return *i < song.h.m ? song.log[SONG_LOG - 1 - (*i)++] : 0; }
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
    comp_fresh(&comp, in ? &song.h.evening : &evening);
    if (!in) p_cs = req.cs;                /* (what was asked for over the song ended with it: no concert is planned for it) */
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
static void song_compose(void)             /* cm_idle, a song playing as it was */
{
    if (leaving) return;
    if (tk_serial != sg.serial) {
        tk_serial = sg.serial, tk_at = 0, tk_rd = 0, made0 = made;
        tk_rq = tk_arq = 0;
        p_urq = req.urq, p_mg = req.mg;
        song_swap(1);
    }
    while (song_give() && playing && tk_rq && evq_w - evq_r < EVQ) {
        uint32_t w = evq_w;
        int late = sg.resets || req.rq != p_rq || req.arq != p_arq;      /* (asked for already: on to where it was given) */
        if (!late && w != evq_r && evq[(w - 1u) % EVQ].tag == (p_rq << 8 | (p_sub & 0xFFu)) && (int32_t)evq[(w - 1u) % EVQ].e.at > clock_v + LOOK)
            break;
        produce();
    }
}

/* ---- the app's */
song_t *cm_song(void) { return &song; }
void cm_song_mark(int on) { post(C_MARK, !!on, 0); }
void cm_song_state(cm_song_t *s)
{
    int now = sg.mode == CM_SONG_ROLL && !sg.marked;
    s->mode = sg.mode, s->full = sg.full, s->marked = sg.marked, s->over = sg.over;
    s->used = (uint8_t)((sg.n + sg.m) * 100 / (SONG_LOG - LOG_ROOM));
    s->secs = (now || sg.mode == CM_SONG_PLAY ? sg.at : song.h.blocks) / (uint32_t)(VX_SR / VX_BLOCK);
    s->total = song.h.blocks / (uint32_t)(VX_SR / VX_BLOCK);
}
int cm_song_play(void)                     /* the song in the buffer; 0: it plays */
{
    if (song.h.magic != SONG_MAGIC || song.h.n + song.h.m > SONG_LOG || playing) return -1;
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
