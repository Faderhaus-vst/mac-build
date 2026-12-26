#pragma once

#include "GitHub.h"

/**
    Fertige Soundpacks von Faderhaus: Liste (soundpacks.json im Repo Faderhaus-vst/faderhaus), Laden, Entfernen.

    Ein Pack ist ein ZIP mit <Bereich>/<Sound>. Es landet in der Sample-Bibliothek neben den eigenen Sounds, je Bereich in
    einem Ordner mit dem Namen des Packs:

        <Speicherort>/<Genre>/<Bereich>/<Pack>/<Sound>

    Was zu einem Pack gehört, steht in <Speicherort>/.faderhaus/<id>.json. Entfernt wird nur, was dort steht und seither
    nicht verändert wurde.

    soundpacks.json:
    { "format": 1, "packs": [ { "id": "trap-vol-1", "name": "Trap Vol. 1", "genre": "Trap", "version": "1.0.0", "sounds": 153,
        "description": "Deutsch", "description_en": "English", "license": "CC0-1.0",
        "url": "https://github.com/Faderhaus-vst/…/trap-vol-1.zip", "size": 123, "sha256": "…", "preview": "https://….mp3" } ] }
*/
namespace SoundPacks
{
    struct Pack
    {
        juce::String id, name, genre, version, description, descriptionEn, license, url, preview, sha256;
        juce::int64 size = 0;
        int sounds = 0;

        juce::String localDescription() const;
    };

    /** Liest soundpacks.json; unvollständige Einträge und Adressen außerhalb der Organisation Faderhaus-vst fallen weg. */
    bool parse (const juce::String& json, std::vector<Pack>& out);

    /** Liste laden (blockierend). Gibt es die Datei noch nicht, ist das Ergebnis leer und ok. */
    GitHub::Result fetch (std::vector<Pack>& out);

    /** Test: soundpacks.json aus dieser Datei; "url" und "preview" dürfen dann Dateinamen daneben sein. */
    inline juce::File indexOverride;

    /** Geladene Version ("" = nicht geladen). */
    juce::String installedVersion (const juce::File& root, const juce::String& id);

    /** Laden, prüfen (Größe, SHA-256) und einsortieren (blockierend). Eine ältere Version wird dabei ersetzt.
        progress (0..1) gibt false zurück, wenn abgebrochen werden soll; danach ist alles wie vorher. */
    GitHub::Result install (const juce::File& root, const Pack&, const std::function<bool (float)>& progress);

    /** Sounds des Packs in den Papierkorb. Veränderte und eigene Dateien bleiben liegen. */
    GitHub::Result remove (const juce::File& root, const juce::String& id);

    /** Hörprobe in den Zwischenspeicher laden (blockierend). */
    GitHub::Result fetchPreview (const Pack&, juce::File& out);
}
