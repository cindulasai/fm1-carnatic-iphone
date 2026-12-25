#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
#   core/test/run.sh     the native core's tests, each also under the undefined-behaviour sanitizer, side by side
# (the address and thread sanitizers do not start with the Command Line Tools on macOS 26: they hang or crash at launch)
set -u
cd "$(dirname "$0")/.."
O="${TMPDIR:-/tmp}/fm1-core-test.$$"; mkdir -p "$O"; trap 'rm -rf "$O"' EXIT
D=firmware/src/dsp; SRC="fm1_native.c $D/cm.c $D/composer.c $D/raga.c $D/tala.c $D/voices.c"
F="-std=gnu99 -ffp-contract=off -DEN_HOST -Ifirmware/src -Ifirmware/src/dsp -Ifirmware/gen -Wall -Wno-unused-function -Wno-unknown-pragmas"
(cc -O2 $F -o "$O/n" test/native_test.c $SRC -lm && "$O/n" 60 > "$O/1" 2>&1; echo $? > "$O/r1") &
(cc -O1 -g $F -fsanitize=undefined,bounds -fno-sanitize-recover=all -o "$O/s" test/native_test.c $SRC -lm && "$O/s" 5 > "$O/2" 2>&1; echo $? > "$O/r2") &
(cc -O2 $F -o "$O/h" test/host_test.c fm1_host.c $SRC -lm -lpthread && "$O/h" > "$O/3" 2>&1; echo $? > "$O/r3") &
(cc -O1 -g $F -fsanitize=undefined,bounds -fno-sanitize-recover=all -o "$O/t" test/host_test.c fm1_host.c $SRC -lm -lpthread && "$O/t" > "$O/4" 2>&1; echo $? > "$O/r4") &
(cc -O1 -g $F -fsanitize=undefined,bounds -fno-sanitize-recover=all -o "$O/f" test/fuzz_test.c ${SRC#fm1_native.c } -lm && "$O/f" 40 > "$O/5" 2>&1; echo $? > "$O/r5") &
wait
rc=0
for i in 1 2 3 4 5; do
    echo "--- $(echo native native-sanitized host host-sanitized fuzzed-backups | cut -d' ' -f$i)"; head -40 "$O/$i" 2>/dev/null
    [ "$(cat "$O/r$i")" = 0 ] || rc=1
done
[ $rc = 0 ] && echo "core: all passed" || echo "core: FAILED"
exit $rc
