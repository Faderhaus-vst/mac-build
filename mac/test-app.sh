#!/bin/bash
# Testet die gepackte App ohne Netz: test-app.sh <Faderhaus-Mac.zip> <Pakete (<id>/<Release-Datei>)> <Berichte>
work=$(mktemp -d); mkdir -p "$3"; report=$(cd "$3" && pwd); packages=$(cd "$2" && pwd); failed=0
ditto -x -k "$1" "$work"; exe="$work/Faderhaus.app/Contents/MacOS/Faderhaus"
limit() { perl -e 'alarm shift; exec @ARGV' 300 "$@"; }   # timeout gibt es auf dem Mac nicht
limit "$exe" --selftest --out "$work/st" --packages "$packages" || failed=1
limit "$exe" --installtest "$work" || failed=1
limit "$exe" --langtest "$work" || failed=1
for f in "$work/st/selftest.txt" "$work/installtest/installtest.txt" "$work/langtest.txt"; do
    [ -f "$f" ] || { echo "FEHLT: $f"; failed=1; continue; }
    cp "$f" "$report/"; echo "== $(basename "$f")"; cat "$f"; grep -q "\[FAIL\]" "$f" && failed=1
done
# Soundpacks: alle Packs der echten Liste laden, prüfen, einsortieren, entfernen (rund 390 MB)
if [ -n "$SOUNDPACKS" ]; then
    mkdir -p "$work/sp"; perl -e 'alarm shift; exec @ARGV' 1500 "$exe" --soundpacktest "$work/sp" "$report/soundpacks.txt" || failed=1
    echo "== Soundpacks"; cat "$report/soundpacks.txt"; grep -q "ALLES OK" "$report/soundpacks.txt" || failed=1
    for p in products samples; do limit "$exe" --snapshot "$report/page-$p.png" --page $p --lang en; done
fi
# Preset Packs: echte Presets mit dem echten Plugin aufnehmen und ein Bild davon machen
oszillo=$(ls "$packages"/fh-oszillo/*-Mac.vst3.zip 2>/dev/null | head -1)
if [ -n "$oszillo" ]; then
    mkdir -p "$work/pt/presets" "$work/pt/plugin"; ditto -x -k "$oszillo" "$work/pt/plugin"
    curl -fsSLo "$work/pt/pack.zip" https://github.com/Faderhaus-vst/oszillo-presets/releases/download/packs/night-shift.fhpack
    ditto -x -k "$work/pt/pack.zip" "$work/pt/presets"
    limit "$exe" --presettest "$work/pt/presets" "$work/pt/bericht.txt" "$(find "$work/pt/plugin" -name "*.vst3" -maxdepth 2 | head -1)" || failed=1
    echo "== Preset Packs"; cat "$work/pt/bericht.txt"; cp "$work/pt/bericht.txt" "$report/presets.txt"; cp "$work"/pt/presettest-*/bild.png "$report/presets-plugin.png"
    grep -q "ALLES OK" "$work/pt/bericht.txt" || failed=1
    limit "$exe" --snapshot "$report/page-presets.png" --page presets --lang en
    limit "$exe" --snapshot "$report/page-map.png" --page map --lang en
fi
# Fenster wirklich öffnen und fotografieren
"$exe" & pid=$!; sleep 12
kill -0 $pid 2>/dev/null || { echo "App beendet sich nach dem Start"; failed=1; }
screencapture -x "$report/app.png" || true
kill $pid 2>/dev/null; wait $pid 2>/dev/null
# FH FL Updater: eigene Tests, echte Abfrage bei Image-Line, Fenster
if [ -f "$packages/fl-updater/FHFLUpdater-Mac.zip" ]; then
    ditto -x -k "$packages/fl-updater/FHFLUpdater-Mac.zip" "$work/flu"; flu="$work/flu/FH FL Updater.app/Contents/MacOS/FH FL Updater"
    for t in fltest installtest synctest; do limit "$flu" --$t "$work/flu"; f="$work/flu/$t.txt"; echo "== FL Updater $t"; cat "$f"; cp "$f" "$report/flu-$t.txt"; grep -q "^ALLES OK" "$f" || failed=1; done
    if [ -n "$CI" ] && [ ! -e "/Applications/FL Studio 2026.app" ]; then   # nur auf dem Bau-Rechner: eine alte Fassung vortäuschen
        c="/Applications/FL Studio 2026.app/Contents"; mkdir -p "$c/MacOS"; printf '#!/bin/sh
' > "$c/MacOS/OsxFL"
        plutil -create xml1 "$c/Info.plist"; plutil -insert CFBundleShortVersionString -string 26.1.0.1 "$c/Info.plist"
    fi
    limit "$flu" --checkonly "$work/flu/check.txt"; echo "== FL Updater, Abfrage"; cat "$work/flu/check.txt"; [ -z "$CI" ] || grep -q "installed=26.1.0.1" "$work/flu/check.txt" || failed=1; cp "$work/flu/check.txt" "$report/flu-check.txt"
    "$flu" & pid=$!; sleep 12; kill -0 $pid 2>/dev/null || { echo "FL Updater beendet sich nach dem Start"; failed=1; }
    screencapture -x "$report/fl-updater.png" || true; kill $pid 2>/dev/null; wait $pid 2>/dev/null
fi
find ~/Library/Logs/DiagnosticReports -name "*.ips" -newer "$work" -exec cp {} "$report/" \; 2>/dev/null
exit $failed
