#pragma once

#include <juce_core/juce_core.h>

/** Kleine Systemhelfer, getrennt vom Rest. Windows: Platform.cpp (nur dort <windows.h>), Linux: PlatformLinux.cpp, macOS: PlatformMac.mm. */
namespace Platform
{
   #if JUCE_LINUX
    constexpr bool isLinux = true, isMac = false;
    constexpr const char* shortcutSuffix = ".desktop";
    constexpr const char* systemName = "Linux";
    constexpr const char* vst3Root = "~/.vst3";
   #elif JUCE_MAC
    constexpr bool isLinux = false, isMac = true;
    constexpr const char* shortcutSuffix = ".alias";   // werden hier nie angelegt
    constexpr const char* systemName = "macOS";
    constexpr const char* vst3Root = "~/Library/Audio/Plug-Ins/VST3";
   #else
    constexpr bool isLinux = false, isMac = false;
    constexpr const char* shortcutSuffix = ".lnk";
    constexpr const char* systemName = "Windows";
    constexpr const char* vst3Root = "C:\\Program Files\\Common Files\\VST3";
   #endif
    constexpr bool isWindows = ! isLinux && ! isMac;

    /** Programmdatei auf diesem System: "Faderhaus.exe" unter Windows, "Faderhaus" unter Linux, "Faderhaus.app/Contents/MacOS/Faderhaus" unter macOS. */
    inline juce::String exeName (const juce::String& windowsName)
    {
        if (isWindows || ! windowsName.endsWithIgnoreCase (".exe"))
            return windowsName;
        const auto name = windowsName.dropLastCharacters (4);
        return isMac ? name + ".app/Contents/MacOS/" + name : name;
    }

    /** Release-Datei für dieses System. Linux-Dateien heißen wie die von Windows, mit "-Linux" vor der Endung:
        "PB.EQ.vst3.zip" -> "PB.EQ-Linux.vst3.zip", "X-Standalone.zip" -> "X-Standalone-Linux.zip", "X.exe" -> "X-Linux.zip"; macOS ebenso mit "-Mac". */
    juce::String assetName (const juce::String& windowsAsset);

    /** Nachbardatei "<Name><tag><Endung>", z.B. Faderhaus.old.exe (Linux: Faderhaus.old). */
    inline juce::File siblingWithTag (const juce::File& f, const juce::String& tag)
    {
        return ! isWindows ? f.getSiblingFile (f.getFileName() + tag)
                       : f.getSiblingFile (f.getFileNameWithoutExtension() + tag + f.getFileExtension());
    }

   #if JUCE_MAC
    /** Das ganze Bundle (X.app, X.vst3) zu einer Datei darin, sonst die Datei selbst. */
    juce::File bundleOf (const juce::File& program);
    /** Zip entpacken bzw. Bundle kopieren, mit Rechten, Verknüpfungen und gültiger Signatur. */
    bool unpack (const juce::File& zip, const juce::File& folder);
    bool copyBundle (const juce::File& from, const juce::File& to);
    bool launch (const juce::File& program, const juce::String& args = {});
   #else
    inline bool launch (const juce::File& program, const juce::String& args = {})  { return program.startAsProcess (args); }
   #endif

   #if JUCE_WINDOWS
    /** Ordner im Explorer verstecken (unter Linux genügt der Punkt am Namensanfang). */
    void hideFolder (const juce::File& folder);
   #endif

    /** Wohin Programme ohne Admin-Rechte kommen: %LOCALAPPDATA%\Programs bzw. ~/.local/opt. */
    juce::File programsRoot();
    /** Startmenü des Benutzers: ...\Start Menu\Programs bzw. ~/.local/share/applications. */
    juce::File startMenuRoot();
    /** Einstellungsordner der App (absolut bzw. wie bisher "PluginLauncher" unter %APPDATA%). */
    juce::String settingsFolder();

    /** Linux-Programme haben keine Versions-Ressource: die Version steht in einer kleinen Datei daneben.
        Windows: nichts zu tun. */
    void writeFileVersion (const juce::File& program, const juce::String& version);

    /** Startet exe (mit args), sobald dieser Prozess beendet ist. */
    bool startAfterExit (const juce::File& exe, const juce::String& args);
    /** Löscht den Ordner, sobald dieser Prozess beendet ist. */
    void deleteFolderAfterExit (const juce::File& folder);

    /** Portable Fassung: liegt "portable.txt" neben dem Programm, bleiben die Einstellungen im Ordner "Data" daneben
        und Faderhaus fragt nie nach einer Installation. Sonst leer. */
    inline juce::File portableDataFolder()
    {
        const auto exe = juce::File::getSpecialLocation (isMac ? juce::File::currentApplicationFile : juce::File::currentExecutableFile);
        return exe.getSiblingFile ("portable.txt").existsAsFile() ? exe.getSiblingFile ("Data") : juce::File();
    }
    /** Verschlüsselt Text mit dem Windows-Benutzerkonto (DPAPI). Ergebnis ist Base64, leer bei Fehler. */
    juce::String protectString (const juce::String& plainText);

    /** Gegenstück zu protectString. Leer, wenn es nicht entschlüsselt werden kann. */
    juce::String unprotectString (const juce::String& base64);

    /** Prozess-ID der laufenden App. */
    int getProcessId();

    /** Millisekunden seit dem Start dieses Prozesses (Windows-Startzeit des Prozesses, nicht erst ab main). */
    double msSinceProcessStart();

    /** Produktversion aus der Versions-Ressource einer .exe/.dll/.vst3 ("1.2.0"), leer wenn keine. */
    juce::String getFileVersion (const juce::File& file);

    /** True, wenn die Datei gerade von einem Prozess benutzt wird (laufende .exe, geladenes Plugin). */
    bool isFileInUse (const juce::File& file);
}

namespace Platform
{
    /** Titelleiste nahtlos: Windows 11 färbt sie in der Hintergrundfarbe der App, ohne Titeltext und Symbol
        (die Fensterknöpfe bleiben nativ). Auf älterem Windows passiert nichts Sichtbares. */
    void setSeamlessCaption (void* hwnd, juce::uint32 backgroundArgb, juce::uint32 buttonArgb);
}

namespace Platform
{
    /** SID des angemeldeten Benutzers ("S-1-5-21-..."), leer bei Fehler. */
    juce::String currentUserSid();

    /** Startet exe mit Admin-Rechten (Windows fragt per UAC) und wartet. False, wenn abgelehnt oder Exit-Code != 0. */
    bool runElevatedAndWait (const juce::File& exe, const juce::String& arguments, int timeoutMs);

    /** Gibt dem Benutzer mit dieser SID Änderungsrechte auf den Ordner (inkl. Unterordner). Braucht Admin-Rechte. */
    bool grantUserModify (const juce::File& folder, const juce::String& sid);
}

#include <juce_graphics/juce_graphics.h>

namespace Platform
{
    /** Fenster-Symbole setzen: klein (Titelleiste/Vorschau in der Taskleiste, Alt+Tab) und groß (Taskleiste). */
    void setWindowIcons (void* hwnd, const juce::Image& smallIcon, const juce::Image& bigIcon);

    /** Taskleiste und Startmenü hell (true) oder dunkel? Unabhängig von der Farbe der Apps. */
    bool systemUsesLightTheme();

    /** Inhalt eines eigenen Fensters als Bild, samt fremder Fenster darin (Editor eines VST3). handle = Component::getWindowHandle().
        Leeres Bild, wenn es nicht geht. */
    juce::Image captureWindow (void* handle);
    /** Eigenes Fenster hinter alle anderen legen (oder davor), ohne es zu aktivieren. */
    void setWindowBehind (void* handle, bool behind);
}

namespace Platform
{
    /** Verknüpfungen (Startmenü, Desktop, an die Taskleiste angeheftet), die auf oldTarget zeigen, auf newTarget umstellen.
        Im Startmenü und auf dem Desktop bekommt die Verknüpfung dabei den Namen newName.lnk. Gibt die Anzahl zurück. */
    int retargetShortcuts (const juce::File& oldTarget, const juce::File& newTarget, const juce::String& newName,
                           const juce::File& onlyInFolderForTesting = {});

    /** Verknüpfung anlegen (ersetzt eine vorhandene): Ziel, Arbeitsordner und Symbol = target (das Faderhaus-Symbol
        der exe, ausdrücklich gesetzt). */
    bool createShortcut (const juce::File& target, const juce::File& lnk, const juce::String& description);

    /** Verknüpfungen, die schon auf target zeigen: Symbol auf target setzen und alte Namen (oldNames.lnk) in
        newName.lnk umbenennen (Startmenü/Desktop; angeheftete behalten ihren Namen). Gibt die Anzahl geänderter zurück. */
    int refreshShortcuts (const juce::File& target, const juce::String& newName, const juce::StringArray& oldNames,
                          const juce::File& onlyInFolderForTesting = {});

    /** Ziel einer Verknüpfung (.lnk), leer wenn keine lesbare. */
    juce::File shortcutTarget (const juce::File& lnk);

    /** Download-Ordner des Benutzers (Windows-Bibliothek "Downloads", auch wenn verschoben). */
    juce::File downloadsFolder();

    /** Wartet, bis der Prozess mit dieser ID beendet ist (höchstens timeoutMs). */
    void waitForProcessExit (int processId, int timeoutMs);
}

/** Startzeiten messen: Faderhaus.exe --starttimes <datei> schreibt die Marken nach dem Start in die Datei.
    Ohne den Schalter landet nur "erstes Bild" im Protokoll. */
namespace starttime
{
    inline juce::StringArray marks;
    inline void mark (const juce::String& what)
    {
        marks.add (juce::String (Platform::msSinceProcessStart(), 0).paddedLeft (' ', 6) + " ms  " + what);
    }
}
