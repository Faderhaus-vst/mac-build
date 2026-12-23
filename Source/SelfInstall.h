#pragma once

#include <juce_core/juce_core.h>

/**
    Faderhaus installiert sich selbst: Wer Faderhaus.exe herunterlädt und startet, bekommt einen festen Ort
    (%LOCALAPPDATA%\Programs\Faderhaus\Faderhaus.exe), einen Startmenü-Eintrag, optional eine Desktop-Verknüpfung
    und einen Eintrag unter "Apps & Features". Alles ohne Admin-Rechte.

    Die Logik hier kennt kein Fenster; Tests geben über Paths eigene Ordner vor (nie das echte Startmenü).
*/
namespace SelfInstall
{
    struct Paths
    {
        juce::File programs;    // %LOCALAPPDATA%\Programs
        juce::File startMenu;   // ...\Start Menu\Programs
        juce::File desktop;
        bool registry = true;   // Uninstall-Eintrag in HKCU schreiben (Tests: nein)

        static Paths real();
        static Paths forTesting (const juce::File& root);   // root\Programs, root\StartMenu, root\Desktop, ohne Registry
    };

    juce::File installedExe (const Paths&);

    /** Läuft diese exe schon vom festen Ort? */
    bool isInstalledCopy (const juce::File& exe, const Paths&);

    /** Was beim Start einer exe außerhalb des festen Orts passieren soll. */
    enum class Situation
    {
        isInstalled,         // läuft schon vom festen Ort
        notInstalled,        // nichts installiert: Dialog anbieten
        replaceOlder,        // installierte Fassung ist älter: ersetzen, ohne zu fragen
        sameVersion,         // gleiche Version: einfach die installierte starten
        installedIsNewer     // installierte Fassung ist neuer: nachfragen
    };

    Situation classify (const juce::File& exe, const juce::String& ownVersion, const Paths&);

    /** Kopiert exe an den festen Ort, legt Startmenü- (und optional Desktop-)Verknüpfung an, schreibt den
        Uninstall-Eintrag. Ersetzt eine vorhandene Fassung. Fehlertext leer = ok. */
    juce::String install (const juce::File& exe, bool desktopShortcut, const juce::String& version, const Paths&);

    /** Verknüpfungen "Faderhaus.lnk" im Startmenü bzw. auf dem Desktop. */
    juce::File startMenuShortcut (const Paths&);
    juce::File desktopShortcut (const Paths&);

    /** Zeigt lnk auf target? */
    bool shortcutPointsTo (const juce::File& lnk, const juce::File& target);

    /** Verknüpfung auf target anlegen (mit Faderhaus-Symbol) bzw. entfernen (nur wenn sie auf target zeigt). */
    bool createShortcut (const juce::File& lnk, const juce::File& target);
    bool removeShortcut (const juce::File& lnk, const juce::File& target);

    /** Beim Start der installierten Fassung: vorhandene Verknüpfungen auf Symbol und Namen von Faderhaus bringen. */
    int refreshShortcuts (const juce::File& installed);

    /** Uninstall-Eintrag (HKCU) anlegen bzw. Version/Pfad nachziehen. */
    void writeUninstallEntry (const juce::File& installed, const juce::String& version);
    bool hasUninstallEntry();

    /** Faderhaus selbst entfernen: Verknüpfungen, Uninstall-Eintrag; die exe und ihr Ordner werden gelöscht,
        sobald dieser Prozess beendet ist (startet dafür eine versteckte PowerShell). */
    void removeApp (const juce::File& installed, const Paths&);

    /** Startet exe (mit args), sobald dieser Prozess beendet ist - so gibt es nie zwei laufende Faderhaus. */
    bool startAfterExit (const juce::File& exe, const juce::String& args);

    /** Liegt die Datei im Download-Ordner des Benutzers (dann darf man anbieten, sie zu löschen)? */
    bool isInDownloads (const juce::File&);

    /** Selbsttest ohne echtes Startmenü und ohne Registry: schreibt <dir>/installtest.txt, true = alles ok. */
    bool runSelfTest (const juce::File& exe, const juce::String& version, const juce::File& dir);
}
