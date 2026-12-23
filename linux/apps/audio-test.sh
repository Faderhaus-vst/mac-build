#!/bin/bash
# Tontest beider Apps ohne Tonkarte: audio-test.sh <out> <Bilder>. Läuft als normaler Benutzer in einem X-Server.
# Zwei künstliche Lautsprecher (48 und 44,1 kHz) und ein künstliches Mikrofon, gemessen wird, was ankommt.
out=$1 pics=$2
export XDG_RUNTIME_DIR=$(mktemp -d); export HOME=$(mktemp -d); mkdir -p "$pics"
if [ -n "$PIPEWIRE" ]; then   # PIPEWIRE=1: statt PulseAudio, Aufruf in dbus-run-session
    pipewire >/tmp/pw.log 2>&1 & sleep 1; wireplumber >/tmp/wp.log 2>&1 & sleep 1; pipewire-pulse >/tmp/pp.log 2>&1 & sleep 2
else
    pulseaudio --start --exit-idle-time=-1 --log-target=file:/tmp/pulse.log -n -L "module-native-protocol-unix"
    sleep 1
fi
pactl load-module module-null-sink sink_name=box1 rate=48000 "sink_properties='device.description=\"Lautsprecher\"'" >/dev/null
pactl load-module module-null-sink sink_name=box2 rate=44100 "sink_properties='device.description=\"USB Kopfhörer\"'" >/dev/null
pactl load-module module-null-sink sink_name=mikroweg rate=48000 "sink_properties='device.description=\"Testsignal\"'" >/dev/null
pactl load-module module-remap-source master=mikroweg.monitor source_name=mikro "source_properties='device.description=\"USB Mikrofon\"'" >/dev/null
sleep 1; pactl set-default-sink box1; pactl set-default-source mikro
fail=0
check() { if [ "$1" = 1 ]; then echo "[ OK ] $2"; else echo "[FAIL] $2"; fail=1; fi; }
# Pegel (dB) und Grundfrequenz einer Aufnahme
measure() { python3 - "$1" <<'P'
import sys, wave, array
w = wave.open(sys.argv[1]); d = array.array('h', w.readframes(w.getnframes()))[::2]
rms = (sum(v * v for v in d) / max(1, len(d))) ** 0.5 / 32768
up = sum(1 for a, b in zip(d, d[1:]) if a < 0 <= b)
print('%.4f %d' % (rms, round(up * w.getframerate() / max(1, len(d)))))
P
}
record() { timeout "$3" parec --device="$1" --format=s16le --rate=48000 --channels=2 --file-format=wav "$2"; }
gaps() { python3 - "$1" <<'P'
import sys, wave, array
w = wave.open(sys.argv[1]); d = array.array('h', w.readframes(w.getnframes()))[::2]
# Aussetzer: 5 ms lang fast Stille mitten im Dauerton
n = 240; q = [max(map(abs, d[i:i+n]), default=0) for i in range(0, len(d) - n, n)]
print(sum(1 for v in q[20:-20] if v < 300))
P
}
sox -n -r 48000 -c 2 -b 16 /tmp/ton.wav synth 60 sine 440 vol 0.3 2>/dev/null

echo "== Audio Splitter"
"$out/audio-splitter/Audio Splitter" & app=$!
sleep 5
check "$(pactl list short sinks | grep -c faderhaus_splitter)" "virtueller Ausgang angelegt"
import -window root "$pics/audio-splitter-start.png"
kill $app; wait $app 2>/dev/null; sleep 1
check "$([ -f "$HOME/.config/AudioSplitter/AudioSplitter.settings" ] && echo 1)" "Einstellungen in ~/.config/AudioSplitter"
pactl list short modules | awk '/faderhaus/{print $1}' | xargs -r -n1 pactl unload-module
mkdir -p "$HOME/.config/AudioSplitter"
cat > "$HOME/.config/AudioSplitter/AudioSplitter.settings" <<'E'
<?xml version="1.0" encoding="UTF-8"?>
<PROPERTIES>
  <VALUE name="source" val="Audio Splitter Cable Monitor"/>
  <VALUE name="outputs"><OUTPUTS>
    <OUTPUT name="Lautsprecher" enabled="1" muted="0" gainDb="0" delayMs="0"/>
    <OUTPUT name="USB Kopfhörer" enabled="1" muted="0" gainDb="0" delayMs="0"/>
  </OUTPUTS></VALUE>
</PROPERTIES>
E
"$out/audio-splitter/Audio Splitter" & app=$!
sleep 5
paplay --device=faderhaus_splitter /tmp/ton.wav & ton=$!
sleep 6
record box1.monitor /tmp/b1.wav 6 & r1=$!; record box2.monitor /tmp/b2.wav 6 & wait $r1 $! 2>/dev/null; sleep 7
import -window root "$pics/audio-splitter.png"
for b in b1 b2; do
    m=($(measure /tmp/$b.wav)); g=$(gaps /tmp/$b.wav)
    check "$(awk -v r="${m[0]}" -v f="${m[1]}" 'BEGIN{print (r > 0.1 && f > 430 && f < 450)}')" "Ton kommt auf $b an (Pegel ${m[0]}, ${m[1]} Hz)"
    check "$([ "$g" -eq 0 ] && echo 1)" "keine Aussetzer auf $b ($g)"
done
pactl load-module module-null-sink sink_name=box3 sink_properties="device.description=Neu" >/dev/null; sleep 3
import -window root "$pics/audio-splitter-neu.png"
pactl list short modules | awk '/sink_name=box2/{print $1}' | xargs -r pactl unload-module; sleep 4
check "$(kill -0 $app 2>/dev/null && echo 1)" "Gerät abgezogen: App läuft weiter"
record box1.monitor /tmp/b1.wav 3; m=($(measure /tmp/b1.wav))
check "$(awk -v r="${m[0]}" 'BEGIN{print (r > 0.1)}')" "der andere Ausgang spielt weiter"
"$out/audio-splitter/Audio Splitter" --quit; for i in 1 2 3 4 5 6 7 8; do kill -0 $app 2>/dev/null || break; sleep 1; done
check "$(kill -0 $app 2>/dev/null || echo 1)" "beendet sich sauber"
check "$(pactl list short sinks | grep -q faderhaus || echo 1)" "virtueller Ausgang wieder weg"
kill $ton $app 2>/dev/null; wait $ton 2>/dev/null

echo "== Vocal Chain"
paplay --device=mikroweg /tmp/ton.wav & ton=$!
"$out/vocal-chain/Vocal Chain" & app=$!
sleep 8
check "$(pactl list short sources | grep -c faderhaus_vocalchain_mic)" "Mikrofon \"Vocal Chain\" angelegt"
record faderhaus_vocalchain_mic /tmp/vc.wav 6; m=($(measure /tmp/vc.wav)); g=$(gaps /tmp/vc.wav)
check "$(awk -v r="${m[0]}" -v f="${m[1]}" 'BEGIN{print (r > 0.05 && f > 430 && f < 450)}')" "Stimme kommt am Mikrofon \"Vocal Chain\" an (Pegel ${m[0]}, ${m[1]} Hz)"
check "$([ "$g" -eq 0 ] && echo 1)" "keine Aussetzer ($g)"
record box1.monitor /tmp/mon.wav 3; m=($(measure /tmp/mon.wav))
check "$(awk -v r="${m[0]}" 'BEGIN{print (r < 0.001)}')" "Abhören aus: nichts auf den Lautsprechern (${m[0]})"
import -window root "$pics/vocal-chain.png"
"$out/vocal-chain/Vocal Chain" --quit; for i in 1 2 3 4 5 6 7 8; do kill -0 $app 2>/dev/null || break; sleep 1; done
check "$(kill -0 $app 2>/dev/null || echo 1)" "beendet sich sauber"
check "$(pactl list short sources | grep -q faderhaus || echo 1)" "Mikrofon wieder weg"
kill $ton $app 2>/dev/null
for l in de; do for s in audio plugins; do "$out/vocal-chain/Vocal Chain" --lang $l --settings $s --snapshot "$pics/vocal-chain-$s.png" >/dev/null 2>&1; done
"$out/audio-splitter/Audio Splitter" --lang $l --demo --snapshot "$pics/audio-splitter-de.png" >/dev/null 2>&1; done
tail -4 "$HOME"/.config/AudioSplitter/*.log "$HOME"/.config/VocalChainHost/*.log 2>/dev/null
[ -n "$PIPEWIRE" ] && kill $(jobs -p) 2>/dev/null || pulseaudio --kill
exit $fail
