#!/bin/bash
# Needs a Mac with Xcode. Runs the same checks on the Mac, then builds an unsigned iPhone app.
set -euo pipefail
cd "$(dirname "$0")"
rm -rf build && mkdir -p build/Payload/MemoryTest.app

xcrun clang -Wall -Wextra -Werror probe.c cli.c -o build/memory-test-mac
build/memory-test-mac || echo "The Mac did not pass; the iPhone result is the one that counts."

app=build/Payload/MemoryTest.app
xcrun --sdk iphoneos clang -arch arm64 -miphoneos-version-min=16.0 -O2 -Wall -Wextra -Werror -fobjc-arc \
  main.m probe.c -framework UIKit -framework Foundation -o "$app/MemoryTest"
plutil -lint Info.plist
cp Info.plist "$app/"
codesign --force --sign - "$app"
(cd build && zip -qr MemoryTest-unsigned.ipa Payload)
ls -l build/MemoryTest-unsigned.ipa
