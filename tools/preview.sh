#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Draw the app's screens on this Mac, no Xcode or iPhone needed, with the real instrument behind them.
#   tools/preview.sh [OUTDIR]
set -eu
cd "$(dirname "$0")/.."
OUT="${1:-build/preview}"; O=build/mac; mkdir -p "$OUT" "$O"
D=core/firmware/src/dsp
for f in core/fm1_native.c core/fm1_host.c $D/cm.c $D/composer.c $D/raga.c $D/tala.c $D/voices.c; do
    cc -O2 -std=gnu99 -ffp-contract=off -DEN_HOST -Icore/firmware/src -I$D -Icore/firmware/gen -w -c "$f" -o "$O/$(basename "$f" .c).o" &
done
wait
swiftc -O -swift-version 5 -parse-as-library -target arm64-apple-macosx15.0 -import-objc-header App/Bridge.h -Icore \
    App/*.swift tools/Preview.swift "$O"/*.o -o "$O/preview"
"$O/preview" "$OUT"
