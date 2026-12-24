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
# Fenster wirklich öffnen und fotografieren
"$exe" & pid=$!; sleep 12
kill -0 $pid 2>/dev/null || { echo "App beendet sich nach dem Start"; failed=1; }
screencapture -x "$report/app.png" || true
kill $pid 2>/dev/null; wait $pid 2>/dev/null
# FH FL Updater: eigene Tests, echte Abfrage bei Image-Line, Fenster
if [ -f "$packages/fl-updater/FHFLUpdater-Mac.zip" ]; then
    ditto -x -k "$packages/fl-updater/FHFLUpdater-Mac.zip" "$work/flu"; flu="$work/flu/FH FL Updater.app/Contents/MacOS/FH FL Updater"
    for t in fltest installtest synctest; do limit "$flu" --$t "$work/flu"; f="$work/flu/$t.txt"; echo "== FL Updater $t"; cat "$f"; cp "$f" "$report/flu-$t.txt"; grep -q "^ALLES OK" "$f" || failed=1; done
    limit "$flu" --checkonly "$work/flu/check.txt"; echo "== FL Updater, Abfrage"; cat "$work/flu/check.txt"; cp "$work/flu/check.txt" "$report/flu-check.txt"
    "$flu" & pid=$!; sleep 12; kill -0 $pid 2>/dev/null || { echo "FL Updater beendet sich nach dem Start"; failed=1; }
    screencapture -x "$report/fl-updater.png" || true; kill $pid 2>/dev/null; wait $pid 2>/dev/null
fi
find ~/Library/Logs/DiagnosticReports -name "*.ips" -newer "$work" -exec cp {} "$report/" \; 2>/dev/null
exit $failed
