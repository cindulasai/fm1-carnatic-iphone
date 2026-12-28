/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * FM1 Carnatic: the app driver's write allow-list, split out so a host test can check it against storage.c. */
#pragma once
#include <stdint.h>

/* [off, off + n) inside [lo, hi), without wrapping: off + n can overflow, and
 * the 1 MiB part ignores the high address bits, so a wrapped range lands low. */
#define FL_IN(off, n, lo, hi) ((uint32_t)(off) >= (lo) && (uint32_t)(off) <= (hi) && \
                               (uint32_t)(n) <= (hi) - (uint32_t)(off))
/* FM1 Carnatic's own sectors only (storage.c st_sector): 0x97000-0x9EFFF (pack, project B, scenes 1-2, A/B pairs),
 * 0xA1000-0xCAFFF (songs), 0xDC000-0xDFFFF (panel, scene 3), 0xFC000-0xFDFFF (project). Everything else in the old Felucca store, the
 * gaps between these, 0xFE000.. are untouchable by the app's driver.
 * Plain range compares, no table: the driver runs from RAM while the flash is busy. */
#define FL_STORE_OK(off, n) (FL_IN(off, n, 0x97000u, 0x9F000u) || FL_IN(off, n, 0xA1000u, 0xCB000u) || FL_IN(off, n, 0xDC000u, 0xE0000u) || \
                             FL_IN(off, n, 0xFC000u, 0xFE000u))
