#pragma once

#include <juce_core/juce_core.h>

/**
    Sound-Bibliothek als echte Ordner auf der Festplatte (wie eine eigene Sammlung):

        <Speicherort>/<Genre>/<Bereich>/...Sounds (auch Unterordner)

    z.B. "Drill/Hi Hats/hat_01.wav". Genres und Bereiche sind einfach Ordner - so sieht FL Studio dieselbe
    Struktur. Beim Hinzufügen wird jede Datei anhand ihres Namens (und ihrer Ordner) einem Bereich zugeordnet.
*/
namespace SampleLibrary
{
    /** Dateien, die als Sound zählen. */
    bool isSound (const juce::File&);
    bool isMidi (const juce::File&);

    struct Area  { juce::String name; juce::File folder; int sounds = 0; juce::Array<juce::File> files; };
    struct Genre { juce::String name; juce::File folder; int sounds = 0; std::vector<Area> areas; };

    /** Genres mit Bereichen und Anzahl der Sounds (blockierend - im Hintergrund aufrufen). */
    std::vector<Genre> scan (const juce::File& root, const std::function<bool()>& shouldStop = {});

    /** Alle Sounds eines Bereichs (rekursiv), sortiert. */
    juce::Array<juce::File> soundsIn (const juce::File& areaFolder);

    //==============================================================================
    /** Standard-Bereiche, die beim Einsortieren entstehen können (Reihenfolge = Anzeige). */
    juce::StringArray standardAreas();

    /** Welcher Standard-Bereich passt zu dieser Datei? Leer, wenn nicht erkennbar.
        Geprüft werden Dateiname und die Namen der Ordner darüber (z.B. ".../Kicks/xyz.wav"). */
    juce::String classify (const juce::File&, const juce::File& importRoot = {});

    /** Passenden vorhandenen Bereich im Genre finden ("Hi Hats" passt auf "Hat", "HiHats", "Closed Hats" ...).
        Leer, wenn es keinen gibt - dann wird der Standardname neu angelegt. */
    juce::String matchExistingArea (const juce::String& standardArea, const juce::StringArray& existingAreas,
                                    const juce::String& fileName = {});

    //==============================================================================
    /** Ein Sound, der importiert werden soll. */
    struct ImportItem
    {
        juce::File source;
        juce::String area;        // Zielbereich (Ordnername im Genre); leer = noch nicht zugeordnet
        bool automatic = false;   // vom Programm erkannt
    };

    /** Sounds aus Dateien/Ordnern sammeln (ZIPs vorher entpacken). */
    juce::Array<juce::File> collectSounds (const juce::Array<juce::File>& sourcesOrFolders);

    /** ZIP nach tempDir entpacken; gibt den Ordner zurück (leer bei Fehler). */
    juce::File extractZip (const juce::File& zip, const juce::File& tempDir);

    /** Kopiert die Sounds nach <root>/<genre>/<area>/; bestehende Namen bekommen " (2)" usw.
        Gibt die Anzahl kopierter Dateien zurück, Fehler in errors. */
    int import (const juce::File& root, const juce::String& genre, const std::vector<ImportItem>&, juce::StringArray& errors);
}

namespace SampleLibrary
{
    /** Zu welchem Standard-Bereich gehört ein Ordner ("Hat" -> "Hi Hats", "Kick Loops" -> "Loops")? Für das Icon. */
    juce::String standardAreaFor (const juce::String& folderName);

    /** Genres für einen neuen Speicherort (leer - ihre Ordner entstehen erst mit den Sounds). */
    juce::StringArray defaultGenres();

    /** Allgemeine Ordner-Vorschläge für ein unbekanntes Genre. */
    juce::StringArray defaultAreas();

    /** Ordner, die zu diesem Genre passen, wichtigste zuerst - nicht jedes Genre braucht alles
        (Techno keine 808s, Boom Bap keine Snaps ...). Unbekannte Genres bekommen defaultAreas(). Alles Standard-Bereiche,
        also mit Icon. */
    juce::StringArray suggestedAreas (const juce::String& genre);

    /** Bekannte Genres zum schnellen Anlegen (jedes hat eine eigene Farbe und ein eigenes Bildmotiv). */
    juce::StringArray suggestedGenres();

    /** Hat der Ordner schon Unterordner (z.B. eine bestehende Sammlung)? */
    bool hasStructure (const juce::File& root);

    /** Legt die Standard-Genres als leere Ordner an, aber nur, wenn der Speicherort noch leer ist.
        Gibt die Anzahl der angelegten Genres zurück. */
    int createDefaultStructure (const juce::File& root);

    /** Ordner eines Genres, in denen gar keine Datei liegt (auch nicht in Unterordnern). */
    juce::Array<juce::File> emptyAreas (const Genre&);
}

namespace SampleLibrary
{
    /** Eine geplante Verschiebung beim Aufräumen einer bestehenden Sammlung. */
    struct Move { juce::File from, to; juce::String area; };

    /** Plan, um eine bestehende Sammlung ins Ordnersystem zu bringen: jede Datei nach <Genre>/<Standard-Bereich>/<Rest>.
        Typisierte Ordner ("Kick", "Hi Hat/Open") zählen zuerst, sonst der Dateiname. Verschiebt nichts. */
    std::vector<Move> planTidy (const juce::File& root);
}
