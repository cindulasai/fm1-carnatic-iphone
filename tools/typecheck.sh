#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Compile-check the app as an iOS app without Xcode: the Mac SDK's own UIKit (Mac Catalyst).
set -eu
cd "$(dirname "$0")/.."
K="$(xcrun --sdk macosx --show-sdk-path)"; S="$K/System/iOSSupport"
swiftc -typecheck -swift-version 5 -parse-as-library -sdk "$K" -target arm64-apple-ios17.0-macabi \
    -Fsystem "$S/System/Library/Frameworks" -I "$S/usr/lib/swift" -import-objc-header App/Bridge.h -Icore App/*.swift
echo "typecheck: ok"
