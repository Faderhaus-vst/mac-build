#!/bin/bash
# Lädt jedes gepackte VST3 im kleinen Test-Host: check-products.sh <PluginCheck> <Pakete> <Berichte> [arm64|x86_64]
# Je Plugin ein eigener Prozess; ein Absturz trifft nur dieses.
host=$1; mkdir -p "$3"; report=$(cd "$3" && pwd); arch=${4:-$(uname -m)}; failed=0; work=$(mktemp -d)
for zip in "$2"/*/*-Mac.vst3.zip; do
    [ -e "$zip" ] || continue   # nur Programme dabei
    id=$(basename "$(dirname "$zip")"); mkdir -p "$work/$id"; ditto -x -k "$zip" "$work/$id"
    for p in "$work/$id"/*.vst3; do
        perl -e 'alarm shift; exec @ARGV' 120 arch "-$arch" "$host" "$p" "$report/$id.png" 2>"$report/$id.err" || { failed=1; echo "FEHLER	$id	Exit $?"; }
    done
done | tee "$report/ergebnis-$arch.tsv"
grep -q "^FEHLER" "$report/ergebnis-$arch.tsv" && failed=1
find ~/Library/Logs/DiagnosticReports -name "*.ips" -newer "$work" -exec cp {} "$report/" \; 2>/dev/null
exit $failed
