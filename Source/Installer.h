#pragma once

#include "Catalog.h"

/** Erkennen, Installieren, Deinstallieren und Starten. Apps und Standalones unter %LOCALAPPDATA%\Programs,
    VST3-Plugins in den Standard-VST3-Ordner (C:\Program Files\Common Files\VST3\Faderhaus), den jede DAW
    von selbst durchsucht. Der Ordner wird einmalig mit Admin-Freigabe angelegt, danach geht alles ohne. */
namespace Installer
{
    enum class PartKind { app, vst3, standalone, au };   // au: Audio Unit, nur macOS

    struct Installed
    {
        juce::String version;        // höchste gefundene Version, leer = nicht installiert
        bool app = false, vst3 = false, standalone = false, au = false;
        bool vst3InOldFolder = false; // liegt noch im alten Ordner, den DAWs nicht durchsuchen
        bool vst3Legacy = false;      // nur unter früherem Namen/Ordner da (PB X.vst3, früherer VST3-Unterordner): ein Update ersetzt es
        bool programLegacy = false;   // Programm nur am früheren Ort (oldInstalls, z.B. Hummingbird\Hummingbird.exe): ein Update ersetzt es
        juce::File launchable;       // .exe zum Starten (App oder Standalone), sonst leer

        bool any() const noexcept    { return app || vst3 || standalone || au; }
    };

    struct Result
    {
        bool ok = true;
        juce::String error;
        static Result success()                       { return {}; }
        static Result failure (const juce::String& e) { return { false, e }; }
    };

    /** Für Tests: alle Zielordner unter diesem Ordner statt unter %LOCALAPPDATA%\Programs. */
    void setRootForTesting (const juce::File& root);

    juce::File getProgramsFolder();   // %LOCALAPPDATA%\Programs

    /** Wohin VST3-Plugins installiert werden: eingestellter Ordner oder der Standard. */
    juce::File getVst3Folder();
    juce::File getDefaultVst3Folder();    // C:\Program Files\Common Files\VST3\Faderhaus
    juce::File getLegacyVst3Folder();   // früherer Standard ...\früherer VST3-Unterordner (wird beim Installieren geleert)
    /** Frühere Programm-Orte eines Teils (oldInstalls), die es noch gibt, ohne das aktuelle Ziel. */
    std::vector<juce::File> legacyPrograms (const Product&, PartKind);

    /** Alte Bundles eines Produkts: frühere Namen (oldBundles) und frühere Ordner, ohne das aktuelle Ziel. */
    std::vector<juce::File> legacyVst3Bundles (const Product&);
    juce::File getComponentsFolder();     // Audio Units: ~/Library/Audio/Plug-Ins/Components (nur macOS, ohne Unterordner)
    juce::File getOldVst3Folder();        // bis Version 2.0.5: %LOCALAPPDATA%\Programs\Common\VST3 (findet keine DAW)
    void setVst3Folder (const juce::File& folderOrEmptyForDefault);

    /** Kann Faderhaus ohne Admin-Rechte in den Ordner schreiben (legt ihn an, wenn möglich)? */
    bool canWriteTo (const juce::File& folder);

    /** Den VST3-Ordner einmalig mit Admin-Freigabe (UAC) anlegen und dem Benutzer Schreibrechte geben.
        Nicht auf dem Message-Thread (wartet auf das Fenster von Windows). */
    Result prepareVst3Folder();

    /** Bereits installierte Plugins aus dem alten Ordner in den VST3-Ordner verschieben. */
    Result moveFromOldVst3Folder (const std::vector<Product>&, int& moved);

    juce::File getTarget (const Product&, PartKind);
    const ProductPart& getPart (const Product&, PartKind);

    Installed detect (const Product&);

    /** Installiert einen Teil aus einer heruntergeladenen Release-Datei (.zip oder .exe). Nicht auf dem Message-Thread. */
    Result install (const Product&, PartKind, const juce::File& downloadedAsset, const juce::String& version = {});

    Result uninstall (const Product&);
    /** Nur einzelne Teile entfernen (z.B. die Standalone-Fassung, das VST3 bleibt). */
    Result uninstallParts (const Product&, std::vector<PartKind> kinds);

    /** Entfernt übrig gebliebene *.old-Dateien früherer Updates (z.B. wenn die alte .exe noch lief). */
    void cleanUpLeftovers (const std::vector<Product>&);

    //==============================================================================
    /*  Programme (app/standalone) als richtige Windows-Programme: Verknüpfung "<Name>.lnk" im Startmenü (damit die
        Windows-Suche sie findet) und ein Eintrag unter Einstellungen › Apps (HKCU\...\Uninstall\Faderhaus.<id>, ohne
        Admin-Rechte). Deinstallieren dort ruft "Faderhaus.exe --remove <id>" auf und entfernt das ganze Produkt.
        install() und uninstallParts() halten das von selbst aktuell; syncProgramEntries() holt es beim Start nach.
        Im Test (setRootForTesting): Startmenü = <root>\StartMenu, Registry unter HKCU\Software\Faderhaus-Test\Uninstall. */

    juce::File getStartMenuFolder();
    juce::String getUninstallKeyRoot();                  // mit abschließendem "\"
    juce::String getUninstallKey (const juce::String& id); // ...\Faderhaus.<id>\ (mit "\")
    juce::File getStartMenuShortcut (const Product&);    // <Startmenü>\<Name>.lnk

    /** .exe, auf die Verknüpfung und Eintrag zeigen: installiertes Programm (auch am früheren Ort), sonst leer. */
    juce::File programForEntry (const Product&);

    /** Eintrag und Verknüpfung anlegen bzw. nachziehen (Version, Pfad, Symbol), oder entfernen, wenn kein Programm
        (mehr) installiert ist. Produkte ohne app/standalone: nichts. */
    void syncProgramEntry (const Product&);
    void syncProgramEntries (const std::vector<Product>&);

    /** Eintrag eines Produkts, das es im Katalog nicht (mehr) gibt: nur Eintrag und eigene Verknüpfung entfernen. */
    void removeProgramEntry (const juce::String& id);

    /** Welche Faderhaus.exe im Uninstall-Eintrag steht (Standard: die installierte, sonst diese). */
    void setFaderhausExe (const juce::File&);

    //==============================================================================
    /*  Übernommene Installationen ("Plugin suchen…"): ein Produkt, das schon woanders lag (z.B. von der Website
        geladen), verwaltet Faderhaus an seinem Ort weiter - es zählt als installiert, Updates ersetzen es dort,
        Deinstallieren entfernt es dort (in den Papierkorb).
          VST3: der Ordner, in dem das Bundle liegt (ein Update legt es dort unter dem aktuellen Namen ab).
          Programme: die .exe selbst. */
    struct Adopted
    {
        juce::File vst3Folder, appExe, standaloneExe;
        bool empty() const { return vst3Folder == juce::File() && appExe == juce::File() && standaloneExe == juce::File(); }
    };

    void setAdopted (const juce::String& id, const Adopted&);   // leer = vergessen
    Adopted getAdopted (const juce::String& id);
    bool isAdopted (const Product&, PartKind);
    juce::String adoptedToText();                    // zum Speichern in den Einstellungen
    void adoptedFromText (const juce::String&);
    /** Wird gerufen, wenn sich übernommene Orte ändern (z.B. nach dem Deinstallieren) - zum Speichern. Beliebiger Thread. */
    void setAdoptedChangedCallback (std::function<void()>);

    /** Liegt f dort, wo Faderhaus diesen Teil schon verwaltet (Ziel, frühere Orte und Namen, übernommen)? */
    bool isManagedLocation (const Product&, PartKind, const juce::File& f);

    /** Gefundenes übernehmen. VST3: moveToStandard = in den VST3-Ordner verschieben (dort findet es jede DAW),
        sonst an seinem Ort lassen. Programme bleiben an ihrem Ort. Nicht auf dem Message-Thread (der VST3-Ordner kann
        einmal eine Windows-Abfrage brauchen). */
    Result adopt (const Product&, PartKind, const juce::File& found, bool moveToStandard);

    /** Doppelte Kopie in den Papierkorb (nie endgültig löschen). */
    Result moveToRecycleBin (PartKind, const juce::File& found);

    /** Die Datei, deren Version zählt: bei VST3 die DLL im Bundle, sonst die .exe. */
    juce::File versionFileOf (PartKind, const juce::File& location);
}
