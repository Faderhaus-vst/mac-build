#!/bin/sh
# Baut Faderhaus fuer Linux und packt beide Downloads. Laeuft im Container (siehe linux/README.md):
#   sh linux/package.sh <Build-Ordner> <Zielordner>
# Ergebnis (Namen ohne Version, fuer releases/latest/download/...):
#   Faderhaus-Linux.tar.gz            entpacken, starten, installiert sich selbst nach ~/.local/opt/Faderhaus
#   Faderhaus-Linux-Portable.tar.gz   entpacken, starten, Einstellungen bleiben im Ordner daneben
set -e
src=$(cd "$(dirname "$0")/.." && pwd); build=$1; out=$2
[ -n "$out" ] || { echo "Aufruf: package.sh <Build-Ordner> <Zielordner>"; exit 1; }
[ -f "$build/build.ninja" ] || cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --target PluginLauncher
tmp=$(mktemp -d); mkdir -p "$out" "$tmp/a/Faderhaus" "$tmp/b/Faderhaus-Portable"
strip -o "$tmp/a/Faderhaus/Faderhaus" "$build/PluginLauncher_artefacts/Release/Faderhaus"
chmod 755 "$tmp/a/Faderhaus/Faderhaus"
cp "$src/LICENSE" "$tmp/a/Faderhaus/"
cp "$tmp/a/Faderhaus/"* "$tmp/b/Faderhaus-Portable/"
cp "$src/linux/portable.txt" "$tmp/b/Faderhaus-Portable/"
pack() { tar -C "$1" --owner=0 --group=0 --numeric-owner -czf "$out/$3" "$2"; }
pack "$tmp/a" Faderhaus Faderhaus-Linux.tar.gz
pack "$tmp/b" Faderhaus-Portable Faderhaus-Linux-Portable.tar.gz
rm -rf "$tmp"; ls -la "$out"
