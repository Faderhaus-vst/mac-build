#include "SelfInstall.h"
#include "Platform.h"
#include "GitHub.h"
#include "Lang.h"
#include "BinaryData.h"

using namespace juce;

namespace SelfInstall
{
    namespace
    {
       #if JUCE_WINDOWS
        const char* const uninstallKey = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Faderhaus\\";
       #endif

        String linkName (const String& name) { return name + Platform::shortcutSuffix; }

        /** Ohne Datei: notInstalled; ohne lesbare Version: wie älter (ersetzen). */
        Situation compare (const String& ownVersion, bool installedExists, const String& installedVersion)
        {
            if (! installedExists)
                return Situation::notInstalled;
            if (installedVersion.isEmpty())
                return Situation::replaceOlder;
            const int c = GitHub::compareVersions (ownVersion, installedVersion);
            return c > 0 ? Situation::replaceOlder : c == 0 ? Situation::sameVersion : Situation::installedIsNewer;
        }
    }

    Paths Paths::real()
    {
        Paths p;
        p.programs  = Platform::programsRoot();
       #if JUCE_MAC
        // Üblich ist /Applications; wer dort nicht schreiben darf, bekommt ~/Applications
        const File shared ("/Applications");
        const bool inHome = p.programs.getChildFile ("Faderhaus.app").isDirectory();
        if (shared.getChildFile ("Faderhaus.app").isDirectory() || (! inHome && shared.hasWriteAccess()))
            p.programs = shared;
       #endif
        p.startMenu = Platform::startMenuRoot();
        p.desktop   = File::getSpecialLocation (File::userDesktopDirectory);
        return p;
    }

    Paths Paths::forTesting (const File& root)
    {
        Paths p;
        p.programs  = root.getChildFile ("Programs");
        p.startMenu = root.getChildFile ("StartMenu");
        p.desktop   = root.getChildFile ("Desktop");
        p.registry  = false;
        return p;
    }

    File installedExe (const Paths& p) { return Platform::isMac ? p.programs.getChildFile (Platform::exeName ("Faderhaus.exe")) : p.programs.getChildFile ("Faderhaus").getChildFile (Platform::exeName ("Faderhaus.exe")); }

    bool isInstalledCopy (const File& exe, const Paths& p) { return exe == installedExe (p); }

    Situation classify (const File& exe, const String& ownVersion, const Paths& p)
    {
        if (isInstalledCopy (exe, p))
            return Situation::isInstalled;
        const auto target = installedExe (p);
        return compare (ownVersion, target.existsAsFile(), target.existsAsFile() ? Platform::getFileVersion (target) : String());
    }

    String install (const File& exe, bool desktopShortcut, const String& version, const Paths& p)
    {
        const auto target = installedExe (p);
       #if JUCE_MAC
        ignoreUnused (desktopShortcut, version);
        const auto app = Platform::bundleOf (target), oldApp = app.getSiblingFile (app.getFileName() + ".old");
        oldApp.deleteRecursively();
        if (app.exists() && ! app.moveFileTo (oldApp))
            return L ("Die installierte Fassung läuft noch oder ist gesperrt.", "The installed version is still running or locked.");
        if (! Platform::copyBundle (Platform::bundleOf (exe), app))
        {
            app.deleteRecursively();
            if (oldApp.exists())
                oldApp.moveFileTo (app);
            return L ("Kopieren fehlgeschlagen nach ", "Copying failed to ") + app.getFullPathName();
        }
        oldApp.deleteRecursively();
        return {};
       #endif
        if (! target.getParentDirectory().createDirectory().wasOk())
            return L ("Ordner konnte nicht angelegt werden: ", "Could not create the folder: ") + target.getParentDirectory().getFullPathName();

        // Ersetzen wie beim Selbst-Update: alte Fassung erst beiseite, damit nichts halb überschrieben ist
        const auto old = Platform::siblingWithTag (target, ".old");
        old.deleteFile();
        if (target.existsAsFile() && ! target.moveFileTo (old))
            return L ("Die installierte Fassung läuft noch oder ist gesperrt.", "The installed version is still running or locked.");

        if (! exe.copyFileTo (target))
        {
            if (old.existsAsFile())
                old.moveFileTo (target);
            return L ("Kopieren fehlgeschlagen nach ", "Copying failed to ") + target.getFullPathName();
        }
       #if JUCE_LINUX
        target.setExecutePermission (true);
        Platform::writeFileVersion (target, version);
        target.getSiblingFile ("Faderhaus.png").replaceWithData (BinaryData::faderhausicon256_png, BinaryData::faderhausicon256_pngSize);
       #endif
        old.deleteFile();   // klappt nicht, solange sie läuft - dann räumt der nächste Start auf

        createShortcut (startMenuShortcut (p), target);
        if (desktopShortcut)
            createShortcut (SelfInstall::desktopShortcut (p), target);

        // Verknüpfungen auf die heruntergeladene Datei (z.B. angeheftet) zeigen ab jetzt auf die installierte
        if (p.registry)
            Platform::retargetShortcuts (exe, target, "Faderhaus");

        if (p.registry)
            writeUninstallEntry (target, version);
        return {};
    }

    File startMenuShortcut (const Paths& p) { return p.startMenu.getChildFile (linkName ("Faderhaus")); }
    File desktopShortcut (const Paths& p)   { return p.desktop.getChildFile (linkName ("Faderhaus")); }

    bool shortcutPointsTo (const File& lnk, const File& target)
    {
        return lnk.existsAsFile() && Platform::shortcutTarget (lnk) == target;
    }

    bool createShortcut (const File& lnk, const File& target)
    {
        return Platform::createShortcut (target, lnk, "Faderhaus");
    }

    bool removeShortcut (const File& lnk, const File& target)
    {
        return shortcutPointsTo (lnk, target) && lnk.deleteFile();
    }

    int refreshShortcuts (const File& installed)
    {
        return Platform::refreshShortcuts (installed, "Faderhaus", { "Patchbay", "Plugin Launcher", "PluginLauncher" });
    }

   #if ! JUCE_WINDOWS
    // Linux kennt keine Uninstall-Liste: Deinstallieren steht im Rechtsklick-Menü des Startmenü-Eintrags
    void writeUninstallEntry (const File& installed, const String& version)  { Platform::writeFileVersion (installed, version); }
    bool hasUninstallEntry()                                                 { return false; }
   #else
    void writeUninstallEntry (const File& installed, const String& version)
    {
        const String k (uninstallKey);
        const auto exePath = installed.getFullPathName();
        WindowsRegistry::setValue (k + "DisplayName", "Faderhaus");
        WindowsRegistry::setValue (k + "DisplayVersion", version);
        WindowsRegistry::setValue (k + "Publisher", "Faderhaus");
        WindowsRegistry::setValue (k + "DisplayIcon", exePath + ",0");
        WindowsRegistry::setValue (k + "InstallLocation", installed.getParentDirectory().getFullPathName());
        WindowsRegistry::setValue (k + "UninstallString", "\"" + exePath + "\" --uninstall");
        WindowsRegistry::setValue (k + "URLInfoAbout", "https://github.com/Faderhaus-vst/faderhaus");
        WindowsRegistry::setValue (k + "NoModify", (uint32) 1);
        WindowsRegistry::setValue (k + "NoRepair", (uint32) 1);
        WindowsRegistry::setValue (k + "EstimatedSize", (uint32) jmax ((int64) 1, installed.getSize() / 1024));
    }

    bool hasUninstallEntry()
    {
        return WindowsRegistry::valueExists (String (uninstallKey) + "DisplayName");
    }
   #endif

    void removeApp (const File& installed, const Paths& p)
    {
        for (auto* folder : { &p.startMenu, &p.desktop })
        {
            const auto link = folder->getChildFile (linkName ("Faderhaus"));
            if (Platform::shortcutTarget (link) == installed)
                link.deleteFile();
        }

       #if JUCE_WINDOWS
        if (p.registry)
            WindowsRegistry::deleteKey (String (uninstallKey).dropLastCharacters (1));
       #endif

       #if JUCE_MAC
        if (installed == installedExe (p))   // nur die eigene App, nie einen anderen Pfad
            Platform::deleteFolderAfterExit (Platform::bundleOf (installed));
        return;
       #endif

        // Nur den eigenen Ordner "Faderhaus" löschen, nie einen anderen Pfad
        const auto folder = installed.getParentDirectory();
        if (folder.getFileName() != "Faderhaus" || folder.getParentDirectory() != p.programs)
            return;

        Platform::deleteFolderAfterExit (folder);
    }

    bool startAfterExit (const File& exe, const String& args)
    {
        return Platform::startAfterExit (exe, args);
    }

    bool isInDownloads (const File& f)
    {
        return f.isAChildOf (Platform::downloadsFolder());
    }

    bool runSelfTest (const File& exe, const String& version, const File& dir)
    {
        String report;
        bool allOk = true;
        const auto check = [&] (bool ok, const String& what)
        {
            report << (ok ? "[ OK ] " : "[FAIL] ") << what << "\n";
            allOk = allOk && ok;
        };

        dir.deleteRecursively();
        dir.createDirectory();
        const auto p = Paths::forTesting (dir);

       #if JUCE_MAC
        {
            const auto copy = dir.getChildFile ("Downloads/Faderhaus.app/Contents/MacOS/Faderhaus");
            check (Platform::copyBundle (Platform::bundleOf (exe), Platform::bundleOf (copy)) && copy.existsAsFile(), "Bundle kopiert");
            const auto placed = installedExe (p);
            check (classify (copy, version, p) == Situation::notInstalled, "nichts installiert -> Dialog");
            const auto problem = install (copy, false, version, p);
            check (problem.isEmpty() && placed.existsAsFile(), "installieren: " + (problem.isEmpty() ? placed.getFullPathName() : problem));
            check (Platform::getFileVersion (placed) == version, "Version aus Info.plist: " + Platform::getFileVersion (placed));
            check (classify (copy, version, p) == Situation::sameVersion && classify (placed, version, p) == Situation::isInstalled, "installierte Fassung erkannt");
            check (install (copy, false, version, p).isEmpty() && ! p.programs.getChildFile ("Faderhaus.app.old").exists(), "ersetzt, kein Rest");
            ChildProcess sign;
            sign.start (StringArray { "/usr/bin/codesign", "--verify", "--deep", "--strict", Platform::bundleOf (placed).getFullPathName() });
            const auto output = sign.readAllProcessOutput();
            check (sign.getExitCode() == 0, "Signatur nach dem Kopieren gueltig " + output);
            check (! Platform::isFileInUse (placed), "Kopie laeuft nicht");
            check (Platform::isFileInUse (exe), "laufende Fassung erkannt");
            report << (allOk ? "\nALLES OK\n" : "\nFEHLER\n");
            dir.getChildFile ("installtest.txt").replaceWithText (report);
            return allOk;
        }
       #endif

        const auto download = dir.getChildFile ("Downloads").getChildFile (Platform::exeName ("Faderhaus.exe"));
        download.getParentDirectory().createDirectory();
        exe.copyFileTo (download);
        const auto target = installedExe (p);

        // Entscheidungen
        check (classify (download, version, p) == Situation::notInstalled, "nichts installiert -> Dialog");
        check (compare ("2.1.1", true, "2.1.0") == Situation::replaceOlder, "2.1.1 über 2.1.0 -> ersetzen ohne Frage");
        check (compare ("2.1.1", true, "2.1.1") == Situation::sameVersion, "gleiche Version -> installierte starten");
        check (compare ("2.1.0", true, "2.2.0") == Situation::installedIsNewer, "installierte neuer -> nachfragen");
        check (compare ("2.1.1", true, "") == Situation::replaceOlder, "installierte ohne Version -> ersetzen");

        // Installieren ohne Desktop-Verknüpfung
        const auto err = install (download, false, version, p);
        check (err.isEmpty(), "installieren: " + (err.isEmpty() ? String ("ok") : err));
        check (target.existsAsFile() && target.getSize() == download.getSize(), "exe am festen Ort");
        check (download.existsAsFile(), "heruntergeladene Datei bleibt");
        const auto menuLink = p.startMenu.getChildFile (linkName ("Faderhaus"));
        check (Platform::shortcutTarget (menuLink) == target, "Startmenü-Eintrag zeigt auf die installierte exe");
        check (! p.desktop.getChildFile (linkName ("Faderhaus")).exists(), "ohne Häkchen keine Desktop-Verknüpfung");
        check (isInstalledCopy (target, p) && classify (target, version, p) == Situation::isInstalled, "installierte Kopie erkannt");
        check (classify (download, version, p) == Situation::sameVersion, "Download gleicher Version -> nur starten");

        // Ältere installierte Fassung (ohne Versions-Ressource) wird ersetzt, mit Desktop-Verknüpfung
        target.replaceWithText ("alt");
        Platform::writeFileVersion (target, {});
        check (classify (download, version, p) == Situation::replaceOlder, "alte Datei am festen Ort -> ersetzen");
        check (install (download, true, version, p).isEmpty() && target.getSize() == download.getSize(), "ersetzt");
        check (! Platform::siblingWithTag (target, ".old").exists(), "keine .old.exe übrig");
        const auto deskLink = p.desktop.getChildFile (linkName ("Faderhaus"));
        check (Platform::shortcutTarget (deskLink) == target, "Desktop-Verknüpfung mit Häkchen");

       #if JUCE_WINDOWS
        // Alte Verknüpfung (Name Patchbay, ohne eigenes Symbol) wird zu Faderhaus mit Symbol; danach nichts mehr zu tun
        {
            const auto links = dir.getChildFile ("Alt");
            links.createDirectory();
            target.createShortcut ("Patchbay", links.getChildFile ("Patchbay.lnk"));   // JUCE: ohne Symbol-Ort
            const int first = Platform::refreshShortcuts (target, "Faderhaus", { "Patchbay", "Plugin Launcher" }, links);
            const int second = Platform::refreshShortcuts (target, "Faderhaus", { "Patchbay", "Plugin Launcher" }, links);
            check (first == 1 && second == 0 && links.getChildFile ("Faderhaus.lnk").existsAsFile() && ! links.getChildFile ("Patchbay.lnk").exists(),
                   "alte Verknüpfung umbenannt und mit Faderhaus-Symbol (" + String (first) + "/" + String (second) + ")");
        }
       #endif

        // Einstellungen: Desktop-Verknüpfung entfernen und wieder anlegen
        check (removeShortcut (deskLink, target) && ! deskLink.exists(), "Einstellungen: Desktop-Verknüpfung entfernt");
        check (! removeShortcut (deskLink, download), "Entfernen nur, wenn sie auf diese exe zeigt");
        check (createShortcut (deskLink, target) && shortcutPointsTo (deskLink, target), "Einstellungen: Desktop-Verknüpfung angelegt");

        // Fremde Verknüpfung gleichen Namens bleibt beim Entfernen
        const auto other = dir.getChildFile ("Fremd.exe");
        other.replaceWithText ("x");
        const auto otherLink = p.desktop.getChildFile ("Fremd").getChildFile (linkName ("Faderhaus"));
        otherLink.getParentDirectory().createDirectory();
        Platform::createShortcut (other, otherLink, "Fremd");

        // Entfernen: Verknüpfungen weg (Ordner löscht die PowerShell erst nach Prozessende - hier nicht abwarten)
        Paths noDelete = p;
        noDelete.programs = dir.getChildFile ("nicht-hier");   // Sicherung greift: Ordner bleibt
        removeApp (target, noDelete);
        check (! menuLink.exists() && ! deskLink.exists(), "Entfernen: Startmenü und Desktop sauber");
        check (otherLink.exists(), "fremde Verknüpfung unberührt");
        check (target.existsAsFile(), "Sicherung: fremder Programme-Ordner wird nie gelöscht");

        check (! isInDownloads (target), "installierte exe liegt nicht in Downloads");
        check (isInDownloads (Platform::downloadsFolder().getChildFile (Platform::exeName ("Faderhaus.exe"))), "Downloads erkannt");

        report << (allOk ? "\nALLES OK\n" : "\nFEHLER\n");
        dir.getChildFile ("installtest.txt").replaceWithText (report);
        return allOk;
    }
}
