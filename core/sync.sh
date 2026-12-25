#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copy the instrument's own sources from the main repo (fm1-carnatic, the source of truth) into this folder.
# Never edit core/firmware by hand: change fm1-carnatic, then run this again.
#   core/sync.sh [PATH_TO_fm1-carnatic]      (FM1_GEN: where its generated headers are, if not in its build/gen)
set -eu
cd "$(dirname "$0")"
SRC="${1:-$HOME/fm1-carnatic}"; GEN="${FM1_GEN:-$SRC/build/gen}"
[ -f "$SRC/firmware/src/app/cui.c" ] || { echo "sync: no fm1-carnatic in $SRC" >&2; exit 1; }
[ -f "$GEN/felucca_font.h" ] || { echo "sync: build fm1-carnatic once first (build/gen/felucca_font.h)" >&2; exit 1; }
NEW="$(mktemp -d ./.sync.XXXXXX)"
trap 'rm -rf "$NEW"' EXIT
mkdir -p "$NEW/src" "$NEW/hal" "$NEW/gen"
cp -R "$SRC/firmware/src/app" "$SRC/firmware/src/dsp" "$NEW/src/"
cp "$SRC/firmware/src/gfx.c" "$SRC/firmware/src/announce.c" "$SRC/firmware/src/storage.c" "$NEW/src/"
cp "$SRC/firmware/hal/fm1_flash_guard.h" "$NEW/hal/"
cp "$GEN/felucca_font.h" "$GEN/ann_words.h" "$NEW/gen/"
rm -f "$NEW/src/app/main_fm1.c" "$NEW/src/app/plat_fm1.c" "$NEW/src/app/panel.c"    # the hardware's own
rm -rf firmware && mkdir firmware && mv "$NEW/src" "$NEW/hal" "$NEW/gen" firmware/
cp "$SRC/LICENSE" "$SRC/LICENSING.md" .
rm -rf licenses && cp -R "$SRC/licenses" licenses
cp "$SRC/assets/fonts/Barlow-OFL.txt" "$SRC/assets/fonts/UncialAntiqua-OFL.txt" licenses/    # the fonts in gen/felucca_font.h
{
    echo "fm1-carnatic $(git -C "$SRC" rev-parse HEAD)"
    git -C "$SRC" diff --quiet HEAD -- firmware || echo "plus uncommitted firmware changes"
    echo "sources $(find firmware -type f | LC_ALL=C sort | xargs cat | shasum -a 256 | cut -c1-16)"
} > SOURCE
cat SOURCE
