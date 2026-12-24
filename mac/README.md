# Faderhaus für macOS

Stand 23.12.2026: App und erste Plugins gebaut und auf einem Intel-Mac geöffnet, nichts veröffentlicht.

- App: `Source/PlatformMac.mm`. Programme: `/Applications` bzw. `~/Applications`, Plugins: `~/Library/Audio/Plug-Ins/VST3/Faderhaus`,
  Einstellungen: `~/Library/Application Support/Faderhaus`. Nirgends Admin-Rechte.
- Baut auf den Linux-Patches auf: erst `linux/patches/<id>.patch`, dann `adapt.py` (nur die Unterschiede von macOS).
- `adapt.py --juce` legt in JUCE die Einstellungen nach `~/Library/Application Support`. App und Plugins müssen beide damit gebaut
  sein, sonst finden die Plugins die gemeinsame Sprache nicht.
- `products.py` > `products.tsv` (aktuelle Versionen), `build-products.sh`, `check-products.sh`, `build-app.sh`, `test-app.sh`.
- `build.yml` ist der Workflow des Bau-Repos (`.github/workflows/build.yml`, daneben dieser Ordner als `mac/` und der Rest der App).
- Dateinamen wie Windows mit `-Mac` vor der Endung (`FHGain-Mac.vst3.zip`), App: `Faderhaus-Mac.zip`. Ausnahmen im Katalog unter `"mac"`.
- Ohne Entwicklerkonto ad hoc signiert; mit Konto `SIGN_ID` setzen und danach `notarize.sh`.

FH Viewer, FH Visuals und Critter Band haben eigene Mac-Teile (`files/`, am Ende von `adapt.py`), Vocal Chain und Audio Splitter in `apps.py` (virtuelles Kabel: BlackHole),
FH FL Updater in `patches/`. Offen: System-Audio-Mitschnitt in Visuals, VST2 in FH Split/Mixer ungeprüft. Kein Audio Unit, also nicht in Logic Pro und GarageBand.
