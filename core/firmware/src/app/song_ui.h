/* SPDX-License-Identifier: GPL-3.0-only */
/* The player's songs. REC: a song begins there, up to REC again or the end of the music; with nothing
 * playing it starts the music too. SAVE keeps it, as many as there is space for; with none left, the list asks to delete some,
 * and keeps it as soon as it fits. ARP: the list; PLAY plays the one chosen, as it was played, and one plays along on top;
 * OCT- deletes it. The player's own settings wait meanwhile, and are back after it. The engine keeps the moves (dsp/song.h), the flash the songs (storage.c).
 *
 * The flash cannot be written, nor a song begun, while music sounds: both wait 60 ms for the silence (tape.job). */
enum { REC_NO, REC_ON, REC_DONE };         /* DONE: recorded, not saved */
enum { JOB_NO, JOB_FIT, JOB_SAVE, JOB_PLAY, JOB_DROP };
#define SONG_MINUTE 2560                   /* bytes a minute of playing without a rest takes; listening takes far less */
#define SONGS_SPARE 4                      /* blocks not told of: the song that goes past the last minutes told still fits */
#define SONGS_FEW 5                        /* minutes left: a warning */

static void song_say(const char *a, const char *b)
{
    char t[48];
    int n = 0;
    for (; *a && n < 23; a++) t[n++] = *a;
    t[n] = 0;
    ui_say(t, b);
    if (b && *b) for (t[n++] = ' '; *b && n < 47; b++) t[n++] = *b;
    t[n] = 0;
    ann_say(t, 0, ANN_NOW);
}
static char *song_num(char *s, int n)      /* up to 99 */
{
    if (n > 9) *s++ = (char)('0' + n / 10 % 10);
    *s++ = (char)('0' + n % 10);
    *s = 0;
    return s;
}
static const char *song_name(int place)    /* "SONG 7" */
{
    static char s[] = "SONG 00";
    song_num(s + 5, place + 1);
    return s;
}
static void song_time(char *s, uint32_t secs)
{
    int hours = secs >= 6000u;             /* 9:59, 99:59, then 2H05 */
    if (hours) secs /= 60u;
    s = song_num(s, (int)(secs / 60u > 99 ? 99 : secs / 60u));
    *s++ = hours ? 'H' : ':', *s++ = (char)('0' + secs % 60u / 10u), *s++ = (char)('0' + secs % 10u), *s = 0;
}
static int song_at(int from, int d)        /* the next song that way (d: 1, -1), from itself counted; -1: none */
{
    uint32_t a, b;
    for (; from >= 0 && from < PLAT_SONGS; from += d) if (plat_song(from, &a, &b)) return from;
    return -1;
}
static void song_row(void)                 /* the list's row on a song, the nearest */
{
    int i = song_at(tape.row, 1);
    if (i < 0) i = song_at(tape.row, -1);
    tape.row = (int8_t)(i < 0 ? 0 : i);
}
static int songs_need(void)                /* blocks of the storage the recorded song takes */
{
    const song_t *s = cm_song();
    return PLAT_SONG_BLOCKS(sizeof s->h + s->h.n + s->h.m);
}
static int songs_minutes(void)             /* that can still be saved, about */
{
    int n = (plat_songs_room() - SONGS_SPARE) * 4096 / SONG_MINUTE;
    return n < 0 ? 0 : n > 15 ? (n + 2) / 5 * 5 : n;
}
static const char *songs_left(void)        /* "ABOUT 60 MIN LEFT" */
{
    static char t[] = "ABOUT 00 MIN LEFT";
    int n = songs_minutes();
    if (!n) return "NO SPACE LEFT";
    char *e = song_num(t + 6, n);
    memcpy(e, " MIN LEFT", 10);
    return t;
}
static int song_room(const cm_song_t *s)   /* minutes the song being recorded can still go on: its own room, or the storage's */
{
    int used = s->used * (SONG_LOG / 100), own = SONG_LOG - used, all = plat_songs_room() * 4096 - 1000 - used;
    if (all < own) own = all;
    return own <= 0 ? 0 : own / SONG_MINUTE;
}

/* A song not saved: the first press asks, the next within 6 s drops it. 1: wait */
static int song_waits(void)
{
    if (!tape.rec) return 0;
    if (tape.asked && plat_ms() - tape.asked < 6000u) { tape.rec = REC_NO, tape.asked = 0; return 0; }
    tape.asked = plat_ms() | 1u;
    song_say("SAVE YOUR SONG?", "PRESS AGAIN TO DROP IT");
    return 1;
}

static void songs_open(int make)
{
    tape.make = (uint8_t)make, tape.sure = 0;
    song_row();
    ui.page = PAGE_SONGS;
    ui.say_t = 0;
    ann_say(make ? "NO SPACE DELETE A SONG" : "MY SONGS", 0, ANN_NOW);
}

static void song_over(void)                /* played to its end, or stopped */
{
    int place = tape.on - 1;
    if (!tape.on) return;
    tape.on = 0;
    ui.playing = ui.paused = 0;
    cm_song_back();
    play_stage = tape.stage;
    singer_use(tape.singer);
    if (ui.page == PAGE_MAIN) songs_open(0);          /* (the next one is a click away) */
    tape.row = (int8_t)place;
    ann_say("SONG OVER", 0, ANN_NOW);
}
static void song_stop(void)
{
    if (!tape.on) return;
    cm_play(0);
    song_over();
}

static void song_play(int place)
{
    uint32_t a, b;
    if (!plat_song(place, &a, &b)) { song_say(song_name(place), "EMPTY"); return; }
    if (song_waits()) return;
    if (tape.on) song_stop();
    else if (ui.playing || ui.paused) {
        cm_play(0);
        ui.playing = ui.paused = 0;
        cm_set(CP_STAGE, play_stage);
    }
    tape.place = (int8_t)place, tape.job = JOB_PLAY, tape.job_at = plat_ms();
}
static void song_begin(void)               /* the job: it is silent now */
{
    song_t *s = cm_song();
    cm_song_t now;
    int n = plat_song_load(tape.place, s, sizeof *s);
    if (n < (int)sizeof s->h || s->h.magic != SONG_MAGIC || n != (int)sizeof s->h + s->h.n + s->h.m) {
        song_say(song_name(tape.place), n < 0 ? "CANNOT BE READ" : "FROM ANOTHER VERSION");
        return;
    }
    for (int i = 1; i <= s->h.m; i++) s->log[SONG_LOG - i] = s->log[s->h.n + s->h.m - i];     /* the composer's part, to the back again */
    cm_song_state(&now);
    if (cm_song_play()) { song_say(song_name(tape.place), "TRY AGAIN"); return; }
    tape.on = (uint8_t)(tape.place + 1), tape.over = now.over;
    tape.stage = (int8_t)play_stage, tape.singer = (uint8_t)singer_index;
    tape.row = tape.place;
    ui.playing = 1, ui.paused = 0;
    ui.page = PAGE_MAIN;
    song_say(song_name(tape.place), raga_get(s->h.par[CP_RAGA])->name);
}

static int song_save(void);
static void song_keep_at(int place)        /* SAVE: there */
{
    cm_song_mark();
    tape.rec = REC_DONE;
    tape.place = (int8_t)place, tape.job = JOB_SAVE, tape.job_at = plat_ms();
    if (ui.playing) cm_pause(1);
    ui_say("SAVING", 0);
}
static void song_fit(void)                 /* the job: the first empty place, or the list asks for room */
{
    if (!tape.rec) return;
    uint32_t a, b;
    int i = 0;
    while (i < PLAT_SONGS && plat_song(i, &a, &b)) i++;
    if (plat_songs_room() >= songs_need()) song_keep_at(i);
    else songs_open(1);
}
static void song_drop(void)                /* the job */
{
    char t[] = "SONG 00 DELETED";
    int bad = plat_song_drop(tape.place);
    memcpy(song_num(t + 5, tape.place + 1), " DELETED", 9);
    if (ui.playing) cm_pause(0);
    song_row();
    if (bad) song_say("SONG NOT DELETED", "FLASH ERROR");
    else if (tape.make && tape.rec && plat_songs_room() >= songs_need()) song_save();
    else song_say(t, tape.make ? "DELETE ONE MORE" : songs_left());
}
static void song_write(void)               /* the job */
{
    const song_t *s = cm_song();
    const void *part[3] = {&s->h, s->log, s->log + SONG_LOG - s->h.m};
    const uint32_t size[3] = {sizeof s->h, s->h.n, s->h.m};
    const int16_t *p = s->h.par;
    int bad = plat_song_save(tape.place, (uint32_t)(p[CP_RAGA] | p[CP_VOICE] << 8 | p[CP_STAGE] << 16 | p[CP_TALA] << 24),
                             s->h.blocks * VX_BLOCK / 44100u, part, size);
    if (ui.playing) cm_pause(0);
    if (bad) { song_say("SONG NOT SAVED", "FLASH ERROR"); return; }
    tape.rec = REC_NO, tape.asked = 0, tape.make = 0;
    tape.row = tape.place;
    if (ui.page == PAGE_SONGS) ui.page = PAGE_MAIN;
    char t[] = "SONG 00 SAVED";
    memcpy(song_num(t + 5, tape.place + 1), " SAVED", 7);
    song_say(t, songs_left());
}
static int song_save(void)                 /* 1: SAVE was for a song */
{
    if (tape.on) { song_say(song_name(tape.on - 1), "IS SAVED ALREADY"); return 1; }
    if (!tape.rec) return 0;
    cm_song_mark();
    tape.rec = REC_DONE;
    tape.job = JOB_FIT, tape.job_at = plat_ms();          /* (its length is known when the render has marked it) */
    return 1;
}

static const char *song_long(const cm_song_t *s)       /* a recording begins: how long it can be */
{
    static char t[] = "ROOM FOR ABOUT 00 MIN";
    int n = song_room(s);
    tape.near_ = (uint8_t)(n < 1 ? 3 : n <= SONGS_FEW);         /* (said: not again a moment later) */
    if (!n) return "NO SPACE LEFT";
    memcpy(song_num(t + 15, n), " MIN", 5);
    return t;
}
static void song_record(void)              /* REC, on the stage */
{
    cm_song_t s;
    char t[8];
    cm_song_state(&s);
    if (tape.on) { song_say("A SONG IS PLAYING", "HOLD PLAY TO STOP IT"); return; }
    if (tape.rec == REC_ON) {
        cm_song_mark();
        tape.rec = REC_DONE;
        song_time(t, s.secs);
        char a[] = "RECORDED       ";
        for (int i = 0; t[i]; i++) a[9 + i] = t[i], a[10 + i] = 0;
        song_say(a, "SAVE KEEPS IT");
    } else {                               /* from here on; the music, silent or paused, sounds */
        if (song_waits()) return;
        if (ui.paused) music_pause(0);
        else if (!ui.playing) music_begin(play_stage);
        cm_song_rec();
        tape.rec = REC_ON;
        s.used = 0;
        song_say("RECORDING", song_long(&s));
    }
    tape.asked = 0;
}

static void songs_tick(uint32_t now)       /* each frame */
{
    cm_song_t s;
    cm_song_state(&s);
    if (tape.rec && s.mode == CM_SONG_OFF && (tape.rec == REC_DONE || !(ui.playing || ui.paused)))
        tape.rec = REC_NO;                 /* (ended before it began: nothing) */
    if (tape.job && now - tape.job_at >= 60u) {
        int job = tape.job;
        tape.job = JOB_NO;
        if (job == JOB_FIT) song_fit();
        else if (job == JOB_SAVE) song_write();
        else if (job == JOB_DROP) song_drop();
        else song_begin();
        return;
    }
    if (tape.on && s.over != tape.over) {
        cm_status_t st;
        cm_status(&st);
        ui.ends = st.ends;                 /* (its mangalam is not the concert's) */
        song_over();
    }
    if (tape.rec != REC_ON) return;
    if (s.full) {
        tape.rec = REC_DONE;
        song_say("RECORDING IS FULL", "SAVE KEEPS IT");
    } else if (s.mode == CM_SONG_READY && !ui.playing && !ui.paused) {
        tape.rec = REC_DONE;
        song_say("SONG RECORDED", "SAVE KEEPS IT");
    } else {                               /* 5 minutes left, 1, none: once each */
        int n = song_room(&s), near_ = n < 1 ? 3 : n < 2 ? 2 : n <= SONGS_FEW;
        if (near_ > tape.near_) {
            tape.near_ = (uint8_t)near_;
            song_say("RECORDING", near_ == 3 ? "THE LAST MINUTE" : near_ == 2 ? "ABOUT 1 MINUTE LEFT" : "ABOUT 5 MINUTES LEFT");
        }
    }
}

static uint32_t songs_input(uint32_t down)            /* the list; what is left for the others */
{
    uint32_t a, b;
    int d = study_limit(plat_enc(EN_SELECT), -100, 100) + study_limit(plat_enc(EN_PRESET), -100, 100), there = plat_song(tape.row, &a, &b);
    if (tape.sure && (d || down)) {        /* delete it? PLAY: yes; anything else: no */
        tape.sure = 0;
        if (!(down & (1u << B_PLAY))) { ann_say("KEPT", 0, ANN_NOW); return down & (1u << B_HOME); }
        if (tape.on == tape.row + 1) { song_stop(); ui.page = PAGE_SONGS; }
        tape.place = tape.row, tape.job = JOB_DROP, tape.job_at = plat_ms();
        if (ui.playing) cm_pause(1);
        return 0;
    }
    if (d && there) {
        for (; d; d += d < 0 ? 1 : -1) {
            int i = song_at(tape.row + (d < 0 ? -1 : 1), d < 0 ? -1 : 1);
            if (i < 0) break;
            tape.row = (int8_t)i;
        }
        plat_song(tape.row, &a, &b);
        ann_say(song_name(tape.row), raga_get((int)(a & 255) % RAGA_N)->name, ANN_NOW);
    }
    if (down & (1u << B_OCTDN)) {
        if (there) tape.sure = 1, ui.say_t = 0, ann_say("DELETE ", song_name(tape.row), ANN_NOW);
        return down & ~(1u << B_OCTDN);
    }
    if (down & (1u << B_PLAY)) {
        if (!there) song_say("NO SONGS YET", "REC RECORDS ONE");
        else if (tape.on == tape.row + 1) song_stop();
        else song_play(tape.row);
        return down & ~(1u << B_PLAY);
    }
    if (down & (1u << B_SAVE) && !tape.rec && !tape.on) {
        song_say("NOTHING RECORDED", "REC RECORDS A SONG");
        return down & ~(1u << B_SAVE);
    }
    if (down & ~(1u << B_OCTUP)) {
        if (tape.make && !(down & (1u << B_SAVE))) song_say("SONG NOT SAVED YET", "SAVE ASKS AGAIN");
        tape.make = 0;
    }
    return down;
}
