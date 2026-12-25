/* SPDX-License-Identifier: GPL-3.0-only */
#include "fm1_host.h"
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

#define RING 8192u                      /* frames, a power of two */
static float ring[RING][2];
static atomic_uint ring_w, ring_r, dropouts;
static atomic_int paused, lead = 512;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;   /* the instrument, and all below */
static uint32_t held_btn, held_key;
static float load;
static int started;

static double now_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static void nap(long us)
{
    struct timespec t = {0, us * 1000};
    nanosleep(&t, 0);
}

static void *run(void *arg)
{
    static float block[2 * FM1_BLOCK];
    double busy = 0;
    uint32_t made = 0;
    (void)arg;
#ifdef __APPLE__
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    pthread_setname_np("fm1-engine");
#endif
    for (;;) {
        uint32_t w = atomic_load_explicit(&ring_w, memory_order_relaxed);
        uint32_t fill = w - atomic_load_explicit(&ring_r, memory_order_acquire);
        if (atomic_load(&paused)) {
            nap(5000);
            continue;
        }
        if (fill >= (uint32_t)atomic_load(&lead)) {
            nap(500);
            continue;
        }
        pthread_mutex_lock(&mu);
        double t = now_s();
        fm1_run(block);
        busy += now_s() - t;
        made += FM1_BLOCK;
        if (made >= FM1_RATE) {
            load = (float)(busy * FM1_RATE / made);
            busy = 0;
            made = 0;
        }
        pthread_mutex_unlock(&mu);
        for (uint32_t i = 0; i < FM1_BLOCK; i++) {
            ring[(w + i) & (RING - 1u)][0] = block[2 * i];
            ring[(w + i) & (RING - 1u)][1] = block[2 * i + 1];
        }
        atomic_store_explicit(&ring_w, w + FM1_BLOCK, memory_order_release);
    }
    return 0;
}

int fm1h_start(const uint8_t *saved, size_t len, uint32_t random)
{
    pthread_t th;
    int rc = 0;
    pthread_mutex_lock(&mu);
    if (!started) {
        fm1_load(saved, len);
        fm1_boot(random);
        rc = pthread_create(&th, 0, run, 0);
        if (!rc)
            pthread_detach(th);
        started = !rc;
    }
    pthread_mutex_unlock(&mu);
    return rc;
}
int fm1h_restore(const uint8_t *saved, size_t len, uint32_t random)
{
    int ok;
    pthread_mutex_lock(&mu);
    ok = fm1_load(saved, len);
    if (ok) {
        held_btn = held_key = 0;
        fm1_boot(random);
    }
    pthread_mutex_unlock(&mu);
    return ok;
}
size_t fm1h_save(uint8_t *out, size_t max)
{
    if (max < FM1H_SAVE)
        return 0;
    pthread_mutex_lock(&mu);
    fm1_save(out);
    pthread_mutex_unlock(&mu);
    return FM1H_SAVE;
}

void fm1h_pause(int on) { atomic_store(&paused, on); }
void fm1h_lead(int f) { atomic_store(&lead, f < 256 ? 256 : f > 4096 ? 4096 : f); }

void fm1h_audio(float *l, float *r, int n)
{
    uint32_t at = atomic_load_explicit(&ring_r, memory_order_relaxed);
    uint32_t have = atomic_load_explicit(&ring_w, memory_order_acquire) - at;
    static float last[2];                /* (this thread's only) */
    int i, k = r ? 1 : 2;
    if (!r)
        r = l + 1;
    for (i = 0; i < n && (uint32_t)i < have; i++) {
        l[i * k] = last[0] = ring[(at + (uint32_t)i) & (RING - 1u)][0];
        r[i * k] = last[1] = ring[(at + (uint32_t)i) & (RING - 1u)][1];
    }
    atomic_store_explicit(&ring_r, at + (uint32_t)i, memory_order_release);
    if (i < n && !atomic_load(&paused) && atomic_load(&ring_w))
        atomic_fetch_add(&dropouts, 1u);
    for (; i < n; i++) {                 /* out of sound: fade, never click */
        l[i * k] = last[0] *= 0.99f;
        r[i * k] = last[1] *= 0.99f;
    }
}

#define LOCKED(x) do { pthread_mutex_lock(&mu); x; pthread_mutex_unlock(&mu); } while (0)
static void hold(uint32_t *m, int i, int n, int down)
{
    if (i >= 0 && i < n)
        *m = down ? *m | 1u << i : *m & ~(1u << i);
}
void fm1h_button(int b, int down) { LOCKED(hold(&held_btn, b, FM1_NBTN, down); fm1_button(b, down)); }
void fm1h_key(int k, int down) { LOCKED(hold(&held_key, k, FM1_NKEY, down); fm1_key(k, down)); }
void fm1h_turn(int e, int clicks) { LOCKED(fm1_turn(e, clicks)); }
void fm1h_master(int k) { LOCKED(fm1_master(k)); }
void fm1h_release_all(void) { LOCKED(held_btn = held_key = 0; fm1_release_all()); }
void fm1h_choose(int e, int j)
{
    int at, n;
    pthread_mutex_lock(&mu);
    n = fm1_enc_options(e, &at);
    if (j >= 0 && j < n)
        fm1_turn(e, j - at);
    pthread_mutex_unlock(&mu);
}

void fm1h_view(fm1h_view_t *v)
{
    memset(v, 0, sizeof *v);
    pthread_mutex_lock(&mu);
    for (int e = 0; e < FM1_NENC; e++) {
        fm1_enc_label(e, v->enc[e].name, v->enc[e].value);
        v->enc[e].options = fm1_enc_options(e, &v->enc[e].chosen);
    }
    for (int k = 0; k < FM1_NKEY; k++)
        fm1_key_label(k, v->key[k].text, &v->key[k].octave);
    fm1_status(&v->status);
    v->lit_buttons = fm1_lit_buttons();
    v->held_buttons = held_btn;
    v->held_keys = held_key;
    v->screen_rev = fm1_screen_rev();
    v->flash_rev = fm1_flash_rev();
    v->load = load;
    pthread_mutex_unlock(&mu);
    v->dropouts = atomic_load(&dropouts);
}

int fm1h_screen(uint32_t *rgba, uint32_t *rev)
{
    static uint16_t px[FM1_SCREEN * FM1_SCREEN];   /* (one caller: the UI thread) */
    uint8_t *o = (uint8_t *)rgba;
    uint32_t now;
    pthread_mutex_lock(&mu);
    now = fm1_screen_rev();
    if (now != *rev)
        memcpy(px, fm1_screen(), sizeof px);
    pthread_mutex_unlock(&mu);
    if (now == *rev)
        return 0;
    *rev = now;
    for (int i = 0; i < FM1_SCREEN * FM1_SCREEN; i++) {
        uint32_t c = px[i], r = c >> 11, g = c >> 5 & 63u, b = c & 31u;
        *o++ = (uint8_t)(r << 3 | r >> 2);
        *o++ = (uint8_t)(g << 2 | g >> 4);
        *o++ = (uint8_t)(b << 3 | b >> 2);
        *o++ = 255;
    }
    return 1;
}

int fm1h_options(int e, char (*text)[32], int max)
{
    int at, n;
    pthread_mutex_lock(&mu);
    n = fm1_enc_options(e, &at);
    n = n > max ? max : n;
    for (int j = 0; j < n; j++)
        fm1_enc_option(e, j, text[j]);
    pthread_mutex_unlock(&mu);
    return n;
}
