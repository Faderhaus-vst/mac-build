# Faderhaus für Linux

Bauen im Container (Ubuntu 22.04, läuft damit auf Distributionen ab glibc 2.35: Ubuntu 22.04, Debian 12, Fedora 36, …):

```
docker build -t faderhaus-linux-build linux
docker run --rm -v "${PWD}:/src" -v faderhaus-linux:/w faderhaus-linux-build sh /src/linux/package.sh /w/build-src /src/dist/linux
```

- Fenster, Update und Installation: `Source/PlatformLinux.cpp`. Programme: `~/.local/opt/<Name>`, Plugins: `~/.vst3/Faderhaus`,
  Startmenü: `~/.local/share/applications`, Einstellungen: `~/.config/Faderhaus`. Nirgends Admin-Rechte.
- Test: `Faderhaus --selftest --out <ordner> [--vst3 "<X>-Linux.vst3.zip"]`, dazu `--installtest`, `--langtest`, `--sourcetest`.
- Portabel (auch unter Windows): liegt `portable.txt` neben dem Programm, bleiben die Einstellungen im Ordner `Data` daneben.

`patches/juce-9.0.5.patch` gehört auch in `libs/JUCE` der App (vor dem Bauen `patch -p1` dort): ohne ihn holt ein zweiter
Start das laufende Fenster nicht nach vorn, weil JUCE unter Linux keine Nachrichten zwischen Programmen kennt.

## Release-Dateien der Produkte

Wie bei Windows, mit `-Linux` vor der Endung: `PB.EQ.vst3.zip` → `PB.EQ-Linux.vst3.zip`, `X-Standalone.zip` →
`X-Standalone-Linux.zip`, `X.exe` → `X-Linux.zip`. Ausnahmen im Katalog am Teil unter `"linux": { "asset": …, "exe": … }`.
Ohne Linux-Datei im Release zeigt die App „Noch nicht für Linux“.

## Alle Produkte bauen

`fetch-products.sh` holt die Release-Tags. Die Linux-Anpassungen sind seit dem 23.12.2026 auf `main` der Produkt-Repos (Commit
„Linux build“), ältere Tags haben sie noch nicht: dort `main` nehmen. `patches/juce-9.0.5.patch` in JUCE anwenden, dann `build-products.sh`, `check-products.sh` (lädt jedes VST3 im Test-Host `plugin-check`) und `package-products.py`.
FH Viewer braucht `EXTRA="-DFHVIS_ENGINE_PATH=<pb-visuals>/Engine"`, FH Master `FH_MODULES_DIR=<Ordner mit "PB EQ 2" usw.>`.
Container immer mit `--memory` begrenzen.

## Vocal Chain und Audio Splitter

`Source/PulseAudioDevices.*` (in beiden Repos gleich) ist die Audio-Anbindung für PulseAudio und PipeWire. Statt VB-CABLE legen
die Apps ihren virtuellen Ausgang (Vocal Chain auch ein Mikrofon) selbst an. Texte, die unter Linux anders lauten:
`Source/LinuxTexts.inc`.

## Neue Version der App

`VERSION` hochzählen, Pakete bauen (`package.sh`), beide Dateien nach `dist/v<Version>/` legen, dann `release.ps1 -Publish`
aus einer normalen PowerShell (nicht aus Git Bash: dort ist ein anderes `tar` im Pfad und Umlaute gehen kaputt).
