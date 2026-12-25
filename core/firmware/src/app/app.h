/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1 Carnatic app: the entry points the platform calls. Included by the unity build after gfx.c, and by the host
 * simulator. */
#pragma once
#include <stdint.h>
#include "plat.h"
#include "../dsp/cm.h"

#ifndef EN_VERSION                       /* a release build passes its own (tools/build.py --release) */
#define EN_VERSION "DEV"
#endif

int settings_load(void);                 /* 0 = loaded; else defaults are in place */
int settings_save(void);                 /* 0 = saved */
void settings_apply(void);               /* every value to the engine (boot, load) */

void ui_init(void);
void ui_frame(void);
void ui_input_only(void);
void ui_say(const char *a, const char *b);
#define UI_SPLASH_N 26                   /* the launch screen's frames (~1.4 s at 55 ms) */
void ui_splash(int f);                   /* frame f of the launch screen (the last: as it stays) */
#ifdef EN_HOST
void host_text(const char *s, int x, int w);   /* (host) every string the screen draws, where, how wide */
#endif
