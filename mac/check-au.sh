#!/bin/bash
# Prüft jede gepackte Audio Unit mit Apples Prüfprogramm (auval, dasselbe wie in Logic) und lädt sie im Test-Host mit Fenster:
#   check-au.sh <PluginCheck> <Pakete> <Berichte>        Installiert nach ~/Library/Audio/Plug-Ins/Components.
host=$1; mkdir -p "$3"; report=$(cd "$3" && pwd); folder=~/Library/Audio/Plug-Ins/Components; mkdir -p "$folder"; start=$(mktemp)
limit() { perl -e 'alarm shift; exec @ARGV' "$@"; }
list=$(mktemp)
for zip in "$2"/*/*-Mac.component.zip; do
    [ -e "$zip" ] || continue
    id=$(basename "$(dirname "$zip")"); name=$(zipinfo -1 "$zip" | head -1 | cut -d/ -f1); rm -rf "$folder/$name"; ditto -x -k "$zip" "$folder"
    printf '%s\t%s\n' "$id" "$folder/$name" >> "$list"
done
killall -9 AudioComponentRegistrar 2>/dev/null; sleep 3; auval -a > "$report/auval-liste.txt" 2>&1
while IFS=$'\t' read -r id path; do
    while read -r code; do
        out="$report/$id.${code%% *}.auval.txt"
        s=$SECONDS; limit 400 auval -v $code < /dev/null > "$out" 2>&1; x=$?
        if grep -q "AU VALIDATION SUCCEEDED" "$out"; then echo "ok	$id	$code	auval $((SECONDS-s)) s, $(grep -c WARNING "$out") Warnungen"
        else echo "FEHLER	$id	$code	auval Exit $x nach $((SECONDS-s)) s: $(grep -iE 'ERROR|FAIL|FATAL' "$out" | head -3 | tr '\n\t' '  ')"; fi
    done < <(python3 -c "import plistlib,sys
for c in plistlib.load(open(sys.argv[1]+'/Contents/Info.plist','rb'))['AudioComponents']: print(c['type'],c['subtype'],c['manufacturer'])" "$path")
    limit 240 "$host" "$path" "$report/$id-au.png" < /dev/null 2> "$report/$id.err" || echo "FEHLER	$id	Test-Host"
done < "$list" | tee "$report/ergebnis-au.tsv"
find ~/Library/Logs/DiagnosticReports -name "*.ips" -newer "$start" -exec cp {} "$report/" \; 2>/dev/null
[ -s "$report/ergebnis-au.tsv" ] && ! grep -q "^FEHLER" "$report/ergebnis-au.tsv"
