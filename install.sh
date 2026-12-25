#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build the app and put it on the iPhone or iPad that is plugged in.   ./install.sh
# Needs Xcode (free, App Store), signed in once with an Apple ID: Xcode > Settings > Accounts.
# Your Apple team is looked up on this Mac each time and never written into this folder.
set -eu
cd "$(dirname "$0")"
say() { printf '\n%s\n' "$*"; }
stop() { printf '\nNot installed: %s\n' "$1" >&2; exit 1; }

X="$(xcode-select -p 2>/dev/null || true)"
case "$X" in *CommandLineTools*|"") X=/Applications/Xcode.app/Contents/Developer ;; esac
[ -x "$X/usr/bin/xcodebuild" ] || stop "Xcode is not on this Mac. Get it from the App Store (free, about 12 GB), open it once, then run this again."
export DEVELOPER_DIR="$X"
xcodebuild -checkFirstLaunchStatus 2>/dev/null || stop "Xcode has not been opened yet. Open it once, accept what it asks and add the iOS platform, then run this again."

T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
xcrun devicectl list devices --json-output "$T/devices.json" >/dev/null 2>&1 || stop "Xcode could not look for devices."
python3 - "$T/devices.json" > "$T/found" <<'PY'
import json, sys
for d in json.load(open(sys.argv[1]))["result"]["devices"]:
    h, c, p = d.get("hardwareProperties", {}), d.get("connectionProperties", {}), d.get("deviceProperties", {})
    if h.get("platform") in ("iOS", "iPadOS") and c.get("transportType") == "wired":
        print(h.get("udid", ""), c.get("pairingState", ""), p.get("developerModeStatus", ""), h.get("marketingName", "device").replace(" ", "_"))
PY
[ -s "$T/found" ] || stop "no iPhone or iPad found. Plug it in with a cable, unlock it and tap Trust."
[ "$(wc -l < "$T/found")" -eq 1 ] || stop "more than one device is plugged in. Leave only the one you want."
read -r UDID PAIRED DEVMODE NAME < "$T/found"
[ "$PAIRED" = paired ] || stop "the device does not trust this Mac yet. Unlock it and tap Trust."
[ "$DEVMODE" = enabled ] || stop "turn on Developer Mode on the device: Settings > Privacy & Security > Developer Mode (it restarts), then run this again."

TEAM="${FM1_TEAM:-}"
[ -n "$TEAM" ] || TEAM="$(security find-certificate -c "Apple Development" -p 2>/dev/null | openssl x509 -noout -subject 2>/dev/null | sed -n 's/.*OU *= *\([A-Z0-9]\{10\}\).*/\1/p')"
[ -n "$TEAM" ] || TEAM="$(defaults read com.apple.dt.Xcode IDEProvisioningTeamByIdentifier 2>/dev/null | sed -n 's/.*teamID = "*\([A-Z0-9]\{10\}\)"*;.*/\1/p' | head -1)"
[ -n "$TEAM" ] || stop "Xcode has no Apple ID yet. Xcode > Settings > Accounts > +, sign in, then run this again."

say "Building for the $(echo "$NAME" | tr _ ' ')..."
xcodebuild -project FM1Carnatic.xcodeproj -scheme FM1Carnatic -configuration Release -destination "id=$UDID" \
    -derivedDataPath build/ios -allowProvisioningUpdates -allowProvisioningDeviceRegistration \
    DEVELOPMENT_TEAM="$TEAM" PRODUCT_BUNDLE_IDENTIFIER="com.fm1carnatic.ios.$(echo "$TEAM" | tr 'A-Z' 'a-z')" build > "$T/log" 2>&1 || {
    grep -E "error:" "$T/log" | sort -u | head -10 >&2; stop "the build failed (above is why)."; }
APP=build/ios/Build/Products/Release-iphoneos/FM1Carnatic.app
codesign --verify --strict "$APP" || stop "the app's signature is not right."
say "Installing..."
xcrun devicectl device install app --device "$UDID" "$APP" > "$T/log" 2>&1 || { tail -5 "$T/log" >&2; stop "the device refused it."; }
say "Installed: FM-1 Carnatic is on the Home Screen. Your saved settings are kept."
echo "The first time only: Settings > General > VPN & Device Management > your Apple ID > Trust."
END="$(security cms -D -i "$APP/embedded.mobileprovision" 2>/dev/null | plutil -extract ExpirationDate raw - 2>/dev/null || true)"
[ -z "$END" ] || echo "It runs until $END; run ./install.sh again before then to renew it."
