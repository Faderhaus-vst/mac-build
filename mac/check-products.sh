#!/bin/bash
# Lädt jedes gepackte VST3 im kleinen Test-Host: check-products.sh <PluginCheck> <Pakete> <Berichte> [arm64|x86_64]
# Je Plugin ein eigener Prozess; ein Absturz trifft nur dieses. Dauert eines über 25 s, wird notiert, woran es gerade arbeitet.
host=$1; mkdir -p "$3"; report=$(cd "$3" && pwd); arch=${4:-$(uname -m)}; failed=0; work=$(mktemp -d)
for zip in "$2"/*/*-Mac.vst3.zip; do
    [ -e "$zip" ] || continue   # nur Programme dabei
    id=$(basename "$(dirname "$zip")"); mkdir -p "$work/$id"; ditto -x -k "$zip" "$work/$id"
    for p in "$work/$id"/*.vst3; do
        s=$SECONDS
        perl -e 'alarm shift; exec @ARGV' 240 arch "-$arch" "$host" "$p" "$report/$id.png" 2>"$report/$id.err" & pid=$!
        ( sleep 25; sample $pid 3 -file "$report/$id.sample.txt" > /dev/null 2>&1 ) & watch=$!
        wait $pid; code=$?; kill $watch 2>/dev/null; wait $watch 2>/dev/null
        [ $code = 0 ] || echo "FEHLER	$id	Exit $code nach $((SECONDS-s)) s"
    done
done | tee "$report/ergebnis-$arch.tsv"
grep -q "^FEHLER" "$report/ergebnis-$arch.tsv" && failed=1
find ~/Library/Logs/DiagnosticReports -name "*.ips" -newer "$work" -exec cp {} "$report/" \; 2>/dev/null
exit $failed
