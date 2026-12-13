#!/bin/bash
# Builds M-Track3r for macOS on a Mac: M-Track3r.app and a .dmg next to this folder's parent.
#
# Needs (once):
#   xcode-select --install        (Apple's compilers, the macOS SDK and git)
#   brew install cmake             (CMake 3.22 or newer; or the installer from cmake.org)
#   an internet connection the first time: CMake downloads JUCE 8.0.17 from GitHub
#
# Run:  bash mac/build_mac.sh
# Options (environment):  ARCHS="arm64"  (only Apple silicon, faster)   ARCHS="x86_64"  (only Intel)
#
# The app is NOT signed with a developer certificate. The first time, open it with right-click > Open,
# or run:  xattr -dr com.apple.quarantine /Applications/M-Track3r.app
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION="$(tr -d ' \r\n' < version.txt)"
ARCHS="${ARCHS:-arm64;x86_64}"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

echo "M-Track3r $VERSION for macOS ($ARCHS)"
cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_OSX_ARCHITECTURES="$ARCHS" \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build-mac --config Release -j "$JOBS"

APP="$(find build-mac -name 'M-Track3r.app' -type d -path '*Release*' | head -n 1)"
if [ -z "$APP" ]; then echo "M-Track3r.app was not made"; exit 1; fi

# an ad-hoc signature (no certificate): Apple silicon does not start unsigned code
codesign --force --deep --sign - "$APP"

OUT="dist-mac"
rm -rf "$OUT"; mkdir -p "$OUT/M-Track3r"
cp -R "$APP" "$OUT/M-Track3r/"
ln -s /Applications "$OUT/M-Track3r/Applications"
cp mac/README-mac.txt "$OUT/M-Track3r/README.txt"
DMG="M-Track3r-$VERSION-macos.dmg"
rm -f "$DMG"
hdiutil create -volname "M-Track3r $VERSION" -srcfolder "$OUT/M-Track3r" -ov -format UDZO "$DMG"
echo
echo "Done: $APP"
echo "      $(pwd)/$DMG"
