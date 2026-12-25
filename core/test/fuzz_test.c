/* SPDX-License-Identifier: GPL-3.0-only */
/* Backups come from outside: broken, cut and hostile ones (every checksum right, the contents nonsense) must never
 * do more than be refused. Run under the sanitizer: any read or write out of place stops it. */
#include "../fm1_native.c"            /* (all of it: the test forges the inner checksums too) */
#undef __attribute__
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static float lr[2 * FM1_BLOCK];
static uint32_t seed = 1;
static uint32_t dice(void) { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
/* Damage to n bytes: a few bytes, or all of them. */
static void spoil(void *p, size_t n, int all)
{
    uint8_t *b = p;
    if (all) for (size_t i = 0; i < n; i++) b[i] = (uint8_t)dice();
    else for (uint32_t i = 1 + dice() % 6u; i--;) b[dice() % n] = dice() & 1 ? 0xFF : (uint8_t)dice();
}
/* Every object the app keeps, spoiled, with all its own marks and sums made right again. */
static void forge(int all)
{
    settings_t t = set_now;
    spoil(&t, sizeof t, all); t.magic = SET_MAGIC; t.n = CP_NPARAMS;
    if (dice() & 1) {                        /* every knob in its range, just past it at times */
        for (int p = 0; p < CP_NPARAMS; p++) t.par[p] = (int16_t)(cm_param(p)->lo + (int)(dice() % (uint32_t)(cm_param(p)->hi - cm_param(p)->lo + 1 + !(dice() % 40u))));
        t.octave = (int8_t)((int)(dice() % 3u) - 1); t.forget = (uint8_t)(dice() % MEM_N);
    }
    t.sum = set_sum(&t);
    st_save(OBJ_PROJ, &t, sizeof t);
    practice_save_t pr;
    memset(&pr, 0, sizeof pr);
    for (int i = 0; i < PR_COUNT; i++) pr.data.v[i] = pr_get(i);
    spoil(&pr.data, sizeof pr.data, all); pr.magic = PRACTICE_MAGIC; pr.sum = practice_sum(&pr.data);
    st_save(OBJ_SCENE2, &pr, sizeof pr);
    for (uint32_t i = dice() % 30u; i--;) st_tail_add(OBJ_SCENE2, dice());
    struct record r = record;
    spoil(&r, sizeof r, all); r.magic = 0x31555453;
    if (dice() % 4u) { r.course = (uint8_t)(dice() % 4u ? dice() % PROGRESS : 255u); r.bpm = (uint8_t)(40 + dice() % 101u); r.raga = (uint8_t)(dice() % RAGA_N); }
    r.sum = record_sum(&r);
    st_save(OBJ_SCENE3, &r, sizeof r);
    for (uint32_t i = dice() % 200u; i--;) st_tail_add(OBJ_SCENE3, dice());
    static uint8_t big[PLAT_STORE_MAX];
    memcpy(big, &a_box[0], sizeof a_box[0]); spoil(big, sizeof a_box[0], all); memcpy(big, &(uint32_t){ANCHOR_MAGIC}, 4);
    st_save(OBJ_PACK, big, sizeof a_box[0]);
    memcpy(big, &a_box[1], sizeof a_box[1]); spoil(big, sizeof a_box[1], all); memcpy(big, &(uint32_t){ANCHOR_MAGIC}, 4);
    st_save(OBJ_PROJ_B, big, sizeof a_box[1]);
    memcpy(big, &a_last, sizeof a_last); spoil(big, sizeof a_last, all); memcpy(big + ((uint8_t *)&a_last.magic - (uint8_t *)&a_last), &(uint32_t){ANCHOR_MAGIC}, 4);
    st_save(OBJ_SCENE1, big, dice() % 8u ? sizeof a_last : dice() % sizeof a_last);
}
static void go_on(int n)
{
    while (n--) {
        fm1_run(lr);
        for (int i = 0; i < 2 * FM1_BLOCK; i++) if (!isfinite(lr[i])) { puts("fuzz: not finite"); exit(1); }
    }
}
static void tap(int b) { fm1_button(b, 1); fm1_button(b, 0); go_on(4); }
static void use(void)                       /* all the pages, all the controls, a little music */
{
    char a[16], b[32]; int at;
    for (int i = 0; i < FM1_NBTN; i++) { tap(i); fm1_turn((int)(dice() % 7u), (int)(dice() % 41u) - 20); fm1_key((int)(dice() % 27u), 1); go_on(2); }
    for (int e = 0; e < FM1_NENC; e++) {
        fm1_enc_label(e, a, b);
        int n = fm1_enc_options(e, &at);
        for (int j = 0; j < n; j++) fm1_enc_option(e, j, b);
    }
    for (int k = 0; k < FM1_NKEY; k++) fm1_key_label(k, a, &at);
    fm1_release_all(); tap(FM1_HOME); tap(FM1_PLAY); go_on(40);
}
int main(int argc, char **argv)
{
    static uint8_t good[FM1_SAVE_SIZE], f[FM1_SAVE_SIZE], was[FM1_SAVE_SIZE];
    int secs = argc > 1 ? atoi(argv[1]) : 20, n = 0, taken = 0;
    time_t end = time(0) + secs;
    fm1_boot(1); go_on(20); tap(FM1_PLAY); tap(FM1_SAVE); tap(FM1_FX); fm1_turn(3, 5); go_on(4); tap(FM1_SAVE); go_on(300);
    fm1_save(good);
    if (!fm1_load(good, sizeof good)) return puts("fuzz: FAILED, a good backup refused"), 1;
    for (size_t len = 0; len < 9; len++) if (fm1_load(good, len)) return puts("fuzz: FAILED, a short one taken"), 1;
    if (fm1_load(0, 0) || fm1_load(good, sizeof good - 1) || fm1_load(good + 1, sizeof good - 1)) return puts("fuzz: FAILED"), 1;
    memcpy(f, good, sizeof f); f[0] = 'X';
    if (fm1_load(f, sizeof f)) return puts("fuzz: FAILED, another file taken"), 1;
    fm1_save(was);
    if (memcmp(was, good, sizeof was)) return puts("fuzz: FAILED, a refused file changed something"), 1;
    for (; time(0) < end; n++) {
        memcpy(f, good, sizeof f);
        if (n % 4 == 0)                     /* plain damage */
            for (int i = 1 + (int)(dice() % 400u); i--;) f[4 + dice() % (sizeof f - 4)] ^= (uint8_t)(1u << dice() % 8u);
        else {                              /* damage that every checksum vouches for */
            fm1_load(good, sizeof good);
            forge(n % 4 == 1);
            fm1_save(f);
        }
        if (!fm1_load(f, sizeof f)) return puts("fuzz: FAILED"), 1;
        fm1_boot(dice());
        settings_t t;                       /* did the forged settings get past the checks? */
        taken += n % 4 && st_load(OBJ_PROJ, &t, sizeof t) == (int)sizeof t && t.sum == set_now.sum && t.magic == set_now.magic;
        use();
    }
    fm1_load(good, sizeof good); fm1_boot(1); go_on(50); use();
    printf("fuzz: ok, %d bad backups loaded and played with, %d forged ones got past every checksum\n", n, taken);
    return taken > n / 10 ? 0 : 1;
}
