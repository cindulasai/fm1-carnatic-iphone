/* SPDX-License-Identifier: GPL-3.0-only */
/* The threaded host in real time: an audio callback every 5 ms, a UI hammering away beside it. */
#include "../fm1_host.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static volatile int done;
static float peak;
static void *audio(void *a)
{
    float l[240], r[240];
    struct timespec t = {0, 5000000};
    (void)a;
    while (!done) {
        fm1h_audio(l, r, 220);
        for (int i = 0; i < 220; i++) if (fabsf(l[i]) > peak) peak = fabsf(l[i]);
        nanosleep(&t, 0);
    }
    return 0;
}
int main(void)
{
    static uint32_t px[240 * 240]; static char opt[256][32]; static uint8_t save[FM1H_SAVE], again[FM1H_SAVE];
    uint32_t rev = 0; int frames = 0, bad = 0;
    fm1h_view_t v;
    pthread_t th;
    struct timespec t = {0, 10000000};
    if (fm1h_start(0, 0, 0)) return 1;
    pthread_create(&th, 0, audio, 0);
    fm1h_button(FM1_PLAY, 1); fm1h_button(FM1_PLAY, 0);
    for (int i = 0; i < 600; i++) {
        if (i % 7 == 0) { fm1h_key(i % 27, 1); fm1h_key(i % 27, 0); }
        if (i % 50 == 0) fm1h_choose(FM1_PRESETS, i / 5);
        if (i == 300) { fm1h_button(FM1_SAVE, 1); fm1h_button(FM1_SAVE, 0); }
        fm1h_view(&v); frames += fm1h_screen(px, &rev);
        if (fm1h_options(FM1_PRESETS, opt, 256) != 154) bad = 1;
        nanosleep(&t, 0);
    }
    fm1h_save(save, sizeof save);
    fm1h_save(again, sizeof again);
    if (fm1h_restore(save, 100, 1) || !fm1h_restore(save, sizeof save, 1)) bad = 1;
    fm1h_save(again, sizeof again);
    done = 1; pthread_join(th, 0);
    printf("host: peak %.3f, %d screens, load %.3f, dropouts %u, playing %d\n", peak, frames, v.load, v.dropouts, v.status.playing);
    if (peak < 0.01f || frames < 60 || !v.status.playing || !v.flash_rev || memcmp(save, again, sizeof save)) bad = 1;
    puts(bad ? "host: FAILED" : "host: ok");
    return bad;
}
