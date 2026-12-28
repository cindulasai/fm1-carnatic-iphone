/* SPDX-License-Identifier: GPL-3.0-only */
/* The native instrument: it boots, sings, keeps its saves, misses no tap, and survives a storm of input. */
#include "../fm1_native.h"
#include "../firmware/src/dsp/cm.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static int bad;
#define CHECK(x) do { if (!(x)) { printf("  FAIL line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
static float lr[2 * FM1_BLOCK], peak;
static double worst, total; static int blocks;
static void run_ms(int ms)
{
    for (int n = ms * 441 / 2560 + 1; n--;) {
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        fm1_run(lr);
        clock_gettime(CLOCK_MONOTONIC, &b);
        double d = (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) * 1e-6;
        total += d; blocks++;
        if (d > worst) worst = d;
        for (int i = 0; i < 2 * FM1_BLOCK; i++) {
            if (!isfinite(lr[i])) { CHECK(!"finite"); return; }
            if (fabsf(lr[i]) > peak) peak = fabsf(lr[i]);
        }
    }
}
static void tap(int b) { fm1_button(b, 1); fm1_button(b, 0); run_ms(20); }   /* no time held at all */
static void show(const char *at)
{
    printf("  %-9s", at);
    for (int e = 0; e < FM1_NENC; e++) { char n[16], v[32]; fm1_enc_label(e, n, v); printf(" [%s|%s]", n, v); }
    puts("");
}
static int playing(void) { fm1_status_t s; fm1_status(&s); return s.playing; }

int main(int argc, char **argv)
{
    int at, n, o, long_run = argc > 1 ? atoi(argv[1]) : 20;
    char t[32], v[32], name[16];
    fm1_boot(0);
    run_ms(300);
    CHECK(peak < 1e-4f && !playing());
    show("main");
    n = fm1_enc_options(FM1_PRESETS, &at);
    CHECK(n == 151);
    for (int j = 0; j < n; j++) {            /* every raga by its place in the list, in one step */
        int cur;
        fm1_enc_options(FM1_PRESETS, &cur);
        fm1_enc_option(FM1_PRESETS, (j * 37) % n, t);
        fm1_turn(FM1_PRESETS, (j * 37) % n - cur);
        run_ms(12);
        fm1_enc_label(FM1_PRESETS, name, v);
        if (strcmp(t, v)) { printf("  FAIL raga %d: %s, got %s\n", j, t, v); bad = 1; }
    }
    for (int e = 0; e < FM1_NENC; e++) {     /* and every choice of the other six */
        if (e == FM1_PRESETS) continue;
        n = fm1_enc_options(e, &at);
        CHECK(n > 1);
        for (int j = n - 1; j >= 0; j--) {
            fm1_enc_options(e, &at);
            fm1_turn(e, j - at);
            run_ms(12);
            fm1_enc_options(e, &at);
            if (at != j) { printf("  FAIL enc %d option %d, got %d\n", e, j, at); bad = 1; }
        }
    }
    peak = 0;
    tap(FM1_PLAY);
    CHECK(playing());
    run_ms(long_run * 1000);
    CHECK(peak > 0.02f && cm_ok());
    printf("  peak %.3f, a block takes %.3f ms, at worst %.3f (it lasts 5.805)\n", peak, total / blocks, worst);
    for (int k = 0; k < FM1_NKEY; k++) { fm1_key_label(k, name, &o); printf(" %s%s", name, o == 1 ? "'" : o == -1 ? "," : ""); }
    puts("");
    /* pages, each with its own names */
    static const struct { int b; const char *n; } P[] = {{FM1_FX, "FX"}, {FM1_SEL, "SEL"}, {FM1_EDIT, "EDIT"}, {FM1_LFO, "LFO"},
        {FM1_GLO, "GLO"}, {FM1_ARP, "ARP"}, {FM1_SEQ, "SEQ"}, {FM1_REC, "REC"}};
    for (unsigned i = 0; i < sizeof P / sizeof *P; i++) { tap(FM1_HOME); tap(P[i].b); run_ms(60); show(P[i].n); }
    /* REC above began a song: SAVE keeps it, through a power-on and through a backup */
    int plat_song(int place, uint32_t *info, uint32_t *secs);
    uint32_t info, secs, r0 = fm1_flash_rev();
    tap(FM1_SAVE);
    run_ms(3000);
    CHECK(fm1_flash_rev() != r0 && plat_song(0, &info, &secs));
    static uint8_t kept[FM1_SAVE_SIZE];
    fm1_save(kept);
    memset(fm1_flash(), 0xFF, FM1_FLASH_SIZE);
    fm1_boot(1);
    run_ms(100);
    CHECK(!plat_song(0, &info, &secs));
    CHECK(fm1_load(kept, sizeof kept));
    fm1_boot(1);
    run_ms(100);
    CHECK(plat_song(0, &info, &secs));
    /* a backup from before the songs is still taken, and leaves them */
    static uint8_t old[4 + 14 * 4096];
    memcpy(old, kept, sizeof old);
    old[3] = '1';
    CHECK(fm1_load(old, sizeof old));
    fm1_boot(1);
    run_ms(100);
    CHECK(plat_song(0, &info, &secs));
    /* SAVE, then a new power-on from the same flash */
    tap(FM1_HOME);
    fm1_enc_options(FM1_K1, &at);
    fm1_turn(FM1_K1, 11 - at);
    run_ms(50);
    uint32_t rev = fm1_flash_rev();
    tap(FM1_SAVE);
    CHECK(fm1_flash_rev() != rev);
    char raga[32], raga2[32];
    fm1_enc_label(FM1_PRESETS, name, raga);
    fm1_boot(12345);
    run_ms(100);
    fm1_enc_label(FM1_PRESETS, name, raga2);
    fm1_enc_options(FM1_K1, &at);
    CHECK(!strcmp(raga, raga2) && at == 11);
    /* a storm */
    srand(7);
    for (int i = 0; i < long_run * 400; i++) {
        int r = rand();
        switch (r % 5) {
        case 0: fm1_button(r / 5 % 16 - 1, r / 100 & 1); break;
        case 1: case 2: fm1_key(r / 5 % 29 - 1, r / 200 & 1); break;
        case 3: fm1_turn(r / 5 % 9 - 1, r / 100 % 2001 - 1000); break;
        default: fm1_master(r / 5 % 1300 - 100);
        }
        if (i % 3 == 0) fm1_run(lr);
        for (int e = -1; e < 9; e++) { fm1_enc_label(e, name, v); n = fm1_enc_options(e, &at); fm1_enc_option(e, r % 200 - 1, t); }
        for (int k = -1; k < 28; k++) fm1_key_label(k, name, &o);
        fm1_status_t s; fm1_status(&s);
    }
    CHECK(cm_ok());
    printf("%s\n", bad ? "native: FAILED" : "native: ok");
    return bad;
}
