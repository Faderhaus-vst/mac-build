#pragma once

#include <juce_core/juce_core.h>

/**
    Plugins in FL Studios Plugin-Datenbank nach Kategorie einsortieren.

    Nach einem Plugin-Scan legt FL Studio für jedes VST3 eine kleine .fst-Datei an:
        Dokumente\Image-Line\FL Studio\Presets\Plugin database\Installed\Effects\VST3\<Name>.fst
    Der Plugin-Browser zeigt außerdem alles unter ...\Plugin database\Effects\<Ordner>\ als Gruppe an.
    Eine Kopie der .fst in Effects\<flFolder>\ reicht, damit das Plugin dort erscheint (FL selbst legt
    genau so eine identische Kopie an, wenn man ein Plugin per Hand in eine Gruppe einordnet).

    Sicherheit: nur Produkte aus dem Katalog; die Quelle muss auf das Bundle des Produkts zeigen;
    vorhandene Dateien werden nur überschrieben/entfernt, wenn Faderhaus sie selbst angelegt hat
    (Liste in <Daten>\fl-sorted.txt). Fremde Dateien bleiben unangetastet.
*/
namespace FlStudio
{
    struct Item
    {
        juce::String productId;
        juce::String name;       // Name des Plugins in FL (= Dateiname der .fst), z.B. "PB Delay"
        juce::String bundle;     // z.B. "PB Delay.vst3" - muss in der .fst vorkommen
        juce::String flFolder;   // z.B. "Delay reverb"; leer = nicht einsortieren
        juce::StringArray oldBundles;   // frühere Bundle-Namen: unsere alten Kopien dazu werden entfernt (PB -> FH)
    };

    struct Result
    {
        int sorted = 0;          // neu kopiert oder aktualisiert
        int alreadyThere = 0;    // lag schon richtig
        int waiting = 0;         // FL hat noch keine .fst angelegt (noch nicht gescannt)
        int foreign = 0;         // fremde Datei am Ziel - nicht angefasst
        int moved = 0;           // eigene Kopie aus einem alten Ordner entfernt (Kategorie geändert)
        juce::StringArray log;
        juce::String error;

        juce::String summary() const;
    };

    /** Standard: Dokumente\Image-Line\FL Studio\Presets\Plugin database (leer, wenn es FL Studio hier nicht gibt). */
    juce::File defaultDatabase();

    /** Sortiert ein. manifest = Liste der von Faderhaus angelegten Dateien (relativ zur Datenbank). */
    Result sort (const juce::File& database, const std::vector<Item>& items, const juce::File& manifest);
}
