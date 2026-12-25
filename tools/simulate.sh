#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Start the app on an iPhone and an iPad simulator, see that it lives, and take its picture.   simulate.sh APP OUTDIR
set -eu
APP="$1"; OUT="$2"; mkdir -p "$OUT"
for kind in iPhone iPad; do
    ID="$(xcrun simctl list devices available | grep "$kind" | head -1 | sed -E 's/.*\(([0-9A-F-]{36})\).*/\1/')"
    xcrun simctl bootstatus "$ID" -b > /dev/null
    xcrun simctl install "$ID" "$APP"
    PID="$(xcrun simctl launch "$ID" com.fm1carnatic.ios | sed 's/.*: //')"
    sleep 12
    kill -0 "$PID" || { echo "$kind: the app has died" >&2; exit 1; }
    xcrun simctl io "$ID" screenshot "$OUT/$kind.png"
    ps -o %cpu=,rss= -p "$PID" | awk -v k="$kind" '{print k ": alive, " $1 "% of a core, " int($2/1024) " MB"}'
    xcrun simctl shutdown "$ID"
done
