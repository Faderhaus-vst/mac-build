#!/bin/bash
# Baut Faderhaus für macOS (Apple-Chips und Intel, ab macOS 11), testet und packt: build-app.sh <JUCE-Ordner> <Build-Ordner> <Zielordner>
# Ergebnis: Faderhaus-Mac.zip (entpacken, starten, bietet den Umzug in den Programme-Ordner an; auch für das Selbst-Update)
set -eo pipefail
here=$(cd "$(dirname "$0")" && pwd); app=$(dirname "$here"); juce=$1 build=$2; mkdir -p "$3"; out=$(cd "$3" && pwd)
[ -e "$app/libs/JUCE/CMakeLists.txt" ] || { rm -rf "$app/libs/JUCE"; mkdir -p "$app/libs"; ln -s "$juce" "$app/libs/JUCE"; }
cmake -S "$app" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build "$build" --target PluginLauncher DesignSystemTest
bundle="$build/PluginLauncher_artefacts/Release/Faderhaus.app"
strip -x "$bundle/Contents/MacOS/Faderhaus"
if [ -n "$SIGN_ID" ]; then codesign --force --timestamp --options runtime --sign "$SIGN_ID" "$bundle"; else codesign --force --sign - "$bundle"; fi
codesign --verify --strict --verbose=2 "$bundle"
lipo -archs "$bundle/Contents/MacOS/Faderhaus"
rm -f "$out/Faderhaus-Mac.zip"
ditto -c -k --norsrc --keepParent "$bundle" "$out/Faderhaus-Mac.zip"
ls -la "$out"
