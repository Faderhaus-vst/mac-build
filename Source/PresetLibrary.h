#pragma once

#include <juce_core/juce_core.h>

/**
    Preset Packs: Instrumente mit ihren Preset-Ordnern.

        Instrument (Name + Speicherort)  ->  Ordner je Bereich (Bass, Keys, Pads ...)  ->  Presets

    Ein Instrument zeigt auf einen echten Ordner. Seine Bereiche sind Unterordner; liegt eine Sammlung anders
    (lose Presets, Ordner je Pack), ordnet die App die Presets nach Ordnername, Kategorie im Preset und Dateiname zu,
    ohne eine Datei zu verschieben. So findet das Instrument selbst seine Presets weiter an ihrem Platz.
*/
namespace PresetLibrary
{
    struct Instrument
    {
        juce::String id, name;
        juce::File folder;          // Speicherort der Presets
        juce::File plugin;          // VST3 zum Vorspielen und für das Bild (leer = noch keins gefunden)
    };

    struct Folder
    {
        juce::String name;
        juce::File folder;          // Ziel für neue Presets (<Speicherort>/<Name>), gibt es vielleicht noch nicht
        juce::Array<juce::File> files;
    };

    /** Bereiche für Presets, Reihenfolge = Anzeige. */
    juce::StringArray standardFolders();
    /** Name eines Bereichs, wenn der Ordnername einer ist ("Basses" -> "Bass"), sonst leer. */
    juce::String standardFolderFor (const juce::String& folderName);

    /** Bereich eines Presets: Ordnernamen bis root, Kategorie im Preset, Kürzel ("BA - "), Wörter im Namen, Tags. Leer = nicht erkannt. */
    juce::String classify (const juce::File& preset, const juce::File& root = {});

    /** Presets eines Instruments nach Bereichen (blockierend - im Hintergrund aufrufen). Nicht Erkanntes steht unter unsorted(). */
    std::vector<Folder> scan (const juce::File& root, const std::function<bool()>& shouldStop = {});
    juce::String unsorted();

    /** Presets aus Dateien, Ordnern (ZIPs vorher entpacken). */
    juce::Array<juce::File> collect (const juce::Array<juce::File>& sourcesOrFolders);

    struct ImportItem { juce::File source; juce::String folder; };
    /** Kopiert nach <root>/<Ordner>/; dieselbe Datei wird nicht doppelt angelegt, gleiche Namen bekommen " (2)". */
    int import (const juce::File& root, const std::vector<ImportItem>&, juce::StringArray& errors);

    /** Freier Dateiname im Ordner ("Name (2).ext"). */
    juce::File freeTarget (const juce::File& folder, const juce::File& source);

    //==============================================================================
    // Liste der Instrumente (JSON in den App-Daten)
    std::vector<Instrument> load (const juce::File& listFile);
    bool save (const juce::File& listFile, const std::vector<Instrument>&);
    juce::String newId (const juce::String& name, const std::vector<Instrument>& existing);

    /** Wo bekannte Instrumente ihre Presets ablegen (nur vorhandene Ordner), sonst leer. */
    juce::File knownPresetFolder (const juce::String& instrumentName);

    /** Installierte VST3 (Standardordner des Systems und extra). */
    juce::Array<juce::File> installedPlugins (const juce::Array<juce::File>& extraFolders = {});
    /** Das VST3 zu einem Instrumentnamen ("Oszillo" -> "FH Oszillo.vst3"), leer wenn keins passt. */
    juce::File matchPlugin (const juce::String& instrumentName, const juce::Array<juce::File>& plugins);
    /** Name ohne Präfix, Leerzeichen und Zusätze, zum Vergleichen: "FH Oszillo (test)" -> "oszillo". */
    juce::String plainName (const juce::String&);
}
