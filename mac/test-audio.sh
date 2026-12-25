#!/bin/bash
# Tontest von Audio Splitter und Vocal Chain auf einem Bau-Rechner ohne Tonkarte: test-audio.sh <Pakete> <Berichte>
# Zwei virtuelle Kabel (BlackHole 2ch und 16ch): ins eine geht ein Ton, am anderen wird gemessen, was die App durchlässt.
[ -n "$CI" ] || { echo "Nur auf Bau-Rechnern (installiert BlackHole und stellt Standardgeräte um)."; exit 1; }
here=$(cd "$(dirname "$0")" && pwd); packages=$1; mkdir -p "$2"; report=$(cd "$2" && pwd); work=$(mktemp -d); failed=0
[ -f "$packages/audio-splitter/AudioSplitter-Mac.zip" ] || [ -f "$packages/vocal-chain/VocalChain-Mac.zip" ] || { echo "keine der beiden Apps dabei"; exit 0; }
limit() { local s=$1; shift; perl -e 'alarm shift; exec @ARGV' "$s" "$@"; }
export HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_INSTALL_CLEANUP=1
limit 600 brew install --cask blackhole-2ch blackhole-16ch; limit 300 brew install sox
sudo killall coreaudiod; sleep 5
check() { if [ "$1" = 1 ]; then echo "[ OK ] $2"; else echo "[FAIL] $2"; failed=1; fi | tee -a "$report/ton.txt"; [ "$1" = 1 ] || failed=1; }
measure() { python3 - "$1" <<'P'
import sys, wave, array
try:
    w = wave.open(sys.argv[1]); c = w.getnchannels(); d = array.array('h', w.readframes(w.getnframes()))[::c]
except Exception: print('0 0 999'); sys.exit()
rms = (sum(v * v for v in d) / max(1, len(d))) ** 0.5 / 32768
up = sum(1 for a, b in zip(d, d[1:]) if a < 0 <= b)
n = 240; q = [max(map(abs, d[i:i+n]), default=0) for i in range(0, len(d) - n, n)]
print('%.4f %d %d' % (rms, round(up * w.getframerate() / max(1, len(d))), sum(1 for v in q[20:-20] if v < 300)))
P
}
record() { limit $(( $3 + 10 )) sox -q -t coreaudio "$1" -b 16 -c 2 "$2" trim 0 "$3"; }
swift "$here/default-device.swift" input "BlackHole 2ch"; check "$([ $? = 0 ] && echo 1)" "BlackHole ist da und Standard-Eingang"
sox -n -r 48000 -c 2 -b 16 "$work/ton.wav" synth 240 sine 440 vol 0.3
sox -q "$work/ton.wav" -t coreaudio "BlackHole 2ch" & tone=$!
sleep 2; record "BlackHole 2ch" "$work/selbst.wav" 3; m=($(measure "$work/selbst.wav"))
check "$(awk -v r="${m[0]}" 'BEGIN{print (r > 0.1)}')" "Messung selbst funktioniert (Pegel ${m[0]}, ${m[1]} Hz)"
if [ $failed = 1 ]; then echo "Auf diesem Rechner lässt sich kein Ton messen, Tontest entfällt."; kill $tone; mv "$report/ton.txt" "$report/ton-nicht-messbar.txt"; exit 0; fi

# Mikrofon-Freigabe für die Testkopien eintragen (sonst wartet macOS auf einen Klick); nur auf dem Wegwerf-Rechner
allow() {
    for db in "$HOME/Library/Application Support/com.apple.TCC/TCC.db" "/Library/Application Support/com.apple.TCC/TCC.db"; do
        sudo sqlite3 "$db" "INSERT OR REPLACE INTO access (service, client, client_type, auth_value, auth_reason, auth_version, indirect_object_identifier, flags) VALUES ('kTCCServiceMicrophone', '$1', 0, 2, 2, 1, 'UNUSED', 0);" || echo "Freigabe ging nicht: $db"
    done
}
allow com.faderhaus.audiosplitter; allow com.faderhaus.vocalchain; sudo killall tccd 2>/dev/null; sleep 2

run() {   # <Name> <Zip> <Bild>
    ditto -x -k "$2" "$work/$3"; open "$work/$3/$1.app"; sleep 12
    check "$(pgrep -xq "$1" && echo 1)" "$1 läuft"
    record "BlackHole 16ch" "$work/$3.wav" 6; screencapture -x "$report/$3.png"
    m=($(measure "$work/$3.wav"))
    check "$(awk -v r="${m[0]}" -v f="${m[1]}" 'BEGIN{print (r > 0.02 && f > 430 && f < 450)}')" "$1: Ton kommt durch (Pegel ${m[0]}, ${m[1]} Hz)"
    check "$([ "${m[2]}" = 0 ] && echo 1)" "$1: keine Aussetzer (${m[2]})"
    # noch zweimal, dazwischen die Gegenprobe ohne App: stockt der Rechner selbst?
    for i in 2 3; do
        record "BlackHole 2ch" "$work/gegen.wav" 6; g=($(measure "$work/gegen.wav")); record "BlackHole 16ch" "$work/$3.wav" 6; m=($(measure "$work/$3.wav"))
        echo "[INFO] $1, Messung $i: ${m[2]} Aussetzer, ohne App ${g[2]}" | tee -a "$report/ton.txt"
    done
    "$work/$3/$1.app/Contents/MacOS/$1" --quit & sleep 8
    check "$(pgrep -xq "$1" || echo 1)" "$1 beendet sich sauber"; pkill -x "$1"
}
if [ -f "$packages/audio-splitter/AudioSplitter-Mac.zip" ]; then
    d="$HOME/Library/Application Support/AudioSplitter"; mkdir -p "$d"
    cat > "$d/AudioSplitter.settings" <<'X'
<?xml version="1.0" encoding="UTF-8"?>
<PROPERTIES>
  <VALUE name="source" val="BlackHole 2ch"/>
  <VALUE name="outputs"><OUTPUTS><OUTPUT name="BlackHole 16ch" enabled="1" muted="0" gainDb="0" delayMs="0"/></OUTPUTS></VALUE>
</PROPERTIES>
X
    run "Audio Splitter" "$packages/audio-splitter/AudioSplitter-Mac.zip" audio-splitter
fi
[ -f "$packages/vocal-chain/VocalChain-Mac.zip" ] && run "Vocal Chain" "$packages/vocal-chain/VocalChain-Mac.zip" vocal-chain
kill $tone 2>/dev/null
cp "$HOME/Library/Application Support/AudioSplitter/"*.log "$HOME/Library/Application Support/VocalChainHost/"*.log "$report/" 2>/dev/null
exit $failed
