/* SPDX-License-Identifier: GPL-3.0-only */
/* The song list (ARP) and the stage's song badge (song_ui.h). */
static void songs_draw(void)
{
    int list[PLAT_SONGS], n = 0, at = 0, few = songs_minutes() <= SONGS_FEW, room = plat_songs_room();
    uint32_t info, secs;
    char t[24];
    for (int i = song_at(0, 1); i >= 0; i = song_at(i + 1, 1)) {
        if (i == tape.row) at = n;
        list[n++] = i;
    }
    int top = study_limit(at - 3, 0, n > 8 ? n - 8 : 0);
    for (int half = 0; half < 2; half++) {
        cv_begin(240, 120, ink);
        if (!half) {                       /* how much can still be saved: in words, and as what is left of the line */
            cv_rect(0, 0, 240, 25, plum);
            ui_text(8, 4, &FONT_B, tape.make ? "MAKE ROOM" : "MY SONGS", tape.make ? coral : gold, 0);
            ui_text(232 - text_w(&FONT_XS, songs_left()), 6, &FONT_XS, songs_left(), few ? coral : mint, 0);
            cv_rect(0, 24, 240, 2, dim_col);
            cv_rect(0, 24, room * 240 / PLAT_SONGS, 2, few ? coral : mint);
        }
        if (!n && !half) ui_text(120, 70, &FONT_S, "NO SONGS YET", white, 1);
        for (int i = half * 4; i < half * 4 + 4 && top + i < n; i++) {
            int song = list[top + i], y = (half ? 0 : 28) + (i & 3) * 23, now = song == tape.row;
            uint16_t c = now ? ink : white;
            plat_song(song, &info, &secs);
            cv_rect(6, y, 224, 21, now ? ivory : plum);
            song_num(t, song + 1);
            ui_text(22, y + 3, &FONT_B, t, c, 1);
            const char *name = raga_get((int)(info & 255) % RAGA_N)->name;
            ui_text(42, y + 3, text_w(&FONT_B, name) > 134 ? &FONT_XS : &FONT_B, name, c, 0);
            song_time(t, secs);
            ui_text(224 - text_w(&FONT_B, t), y + 3, &FONT_B, t, tape.on == song + 1 ? now ? rose : gold : c, 0);
        }
        if (n > 8) {
            int y = 28 + top * 184 / n, h = 8 * 184 / n;
            if (half) y -= 120;
            cv_rect(234, y, 3, h, sandal);
        }
        if (half && tape.sure) {
            memcpy(t, "DELETE ", 7), memcpy(t + 7, song_name(tape.row), 8), memcpy(t + (tape.row > 8 ? 14 : 13), "?", 2);
            cv_rect(0, 91, 240, 29, rose);
            ui_text(120, 90, &FONT_B, t, RGB(255, 255, 255), 1);
            ui_text(120, 105, &FONT_XS, "PLAY YES      ANY OTHER NO", RGB(255, 255, 255), 1);
        } else if (half) {
            if (tape.make)
                ui_text(120, 91, &FONT_XS, "DELETE ONE AND YOUR NEW SONG IS KEPT", coral, 1);
            else if (n) {
                char w[80], voice[24], stage[24], tala[24], *e = w, *end = w + sizeof w - 1;
                const char *words[] = {voice, "  /  ", stage, "  /  ", tala};
                plat_song(tape.row, &info, &secs);
                cm_param_text(CP_VOICE, (int)(info >> 8 & 255), voice, sizeof voice);
                cm_param_text(CP_STAGE, (int)(info >> 16 & 255), stage, sizeof stage);
                cm_param_text(CP_TALA, (int)(info >> 24), tala, sizeof tala);
                for (int k = 0; k < 5; k++) {
                    char *was = e;
                    for (const char *c = words[k]; *c && e < end;) *e++ = *c++;
                    *e = 0;
                    if (k == 4 && text_w(&FONT_XS, w) > 232) was[-5] = 0;      /* (too long: without the tala) */
                }
                ui_text(120, 91, &FONT_XS, w, cream, 1);
            }
            ui_control(120, 105, !n ? "^REC^ RECORDS   ^SAVE^ KEEPS   ^ARP^ BACK" : tape.on == tape.row + 1 ? "^PLAY^ STOP   ^OCT-^ DELETE   ^ARP^ BACK" :
                       tape.make ? "^SELECT^ CHOOSE  ^OCT-^ DELETE  ^ARP^ LATER" : "^PLAY^ LISTEN   ^OCT-^ DELETE   ^ARP^ BACK", 1);
        }
        if (half && !tape.sure) message_box(20);
        cv_blit(0, half ? 120 : 0);
    }
}

static int song_badge(void)               /* the stage's title, on the left: recording, not saved yet, or the song playing. */
{
    cm_song_t s;
    char t[8];
    uint16_t red = battery_low ? silk : coral;            /* (the title is red then) */
    cm_song_state(&s);
    if (tape.on) {
        ui_text(4, 5, &FONT_B, song_name(tape.on - 1), mint, 0);
        cv_rect(0, TITLE_H-2, s.total ? (int)(240u * (s.secs < s.total ? s.secs : s.total) / s.total) : 0, 2, gold);
        return 4 + text_w(&FONT_B, song_name(tape.on - 1));
    }
    cv_rect(4, 9, 9, 7, red), cv_rect(5, 8, 7, 9, red);
    if (tape.rec == REC_ON) {              /* what is left for it, a line that shrinks */
        int n = song_room(&s), all = SONG_LOG / SONG_MINUTE;
        cv_rect(0, TITLE_H-2, n * 240 / all, 2, n <= SONGS_FEW ? red : mint);
    }
    if (tape.rec == REC_ON) song_time(t, s.secs);
    const char *say = tape.rec == REC_ON ? t : "SAVE?";
    ui_text(16, 5, &FONT_B, say, tape.rec == REC_ON ? white : red, 0);
    return 16 + text_w(&FONT_B, say);
}
