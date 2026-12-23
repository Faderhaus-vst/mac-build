#include "Platform.h"

#if JUCE_LINUX

#include <juce_gui_basics/juce_gui_basics.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace juce;

/** Linux-Gegenstück zu Platform.cpp. Alles ohne Admin-Rechte, nach den XDG-Regeln (freedesktop.org). */
namespace Platform
{
    namespace
    {
        File home() { return File::getSpecialLocation (File::userHomeDirectory); }

        /** XDG-Ordner: Umgebungsvariable (nur absolute Pfade gelten), sonst der übliche Ort. */
        File xdg (const char* variable, const char* fallback)
        {
            const auto value = SystemStats::getEnvironmentVariable (variable, {});
            return value.startsWithChar ('/') ? File (value) : home().getChildFile (fallback);
        }

        String shellQuote (const String& s) { return "'" + s.replace ("'", "'\\''") + "'"; }

        /** Befehl für die Shell, losgelöst von diesem Prozess: läuft weiter, wenn Faderhaus beendet ist. */
        bool runDetached (const String& command)
        {
            const auto utf8 = command.toStdString();
            const auto child = fork();
            if (child < 0)
                return false;
            if (child == 0)
            {
                // eigene Sitzung und keine geerbten Dateien (sonst hielte der Helfer z.B. die Sperre "läuft schon")
                setsid();
                for (int fd = 3; fd < 1024; ++fd)
                    ::close (fd);
                if (fork() == 0)
                    execl ("/bin/sh", "sh", "-c", utf8.c_str(), (char*) nullptr);
                _exit (0);
            }
            int status = 0;
            waitpid (child, &status, 0);
            return true;
        }

        /** "warte (höchstens 30 s), bis dieser Prozess beendet ist; ..." */
        String waitForThisProcess()
        {
            return "i=0; while kill -0 " + String (getProcessId()) + " 2>/dev/null && [ $i -lt 150 ]; do sleep 0.2; i=$((i+1)); done; ";
        }

        File versionFile (const File& program) { return program.getSiblingFile ("." + program.getFileName() + ".version"); }

        //==============================================================================
        // .desktop-Dateien (Startmenü, Desktop)

        /** Pfad für die Zeile Exec=: in Anführungszeichen, Sonderzeichen maskiert (Desktop Entry Specification). */
        String execQuote (const String& path)
        {
            auto s = path.replace ("\\", "\\\\").replace ("\"", "\\\"").replace ("`", "\\`").replace ("$", "\\$").replace ("%", "%%");
            return "\"" + s.replace ("\\", "\\\\") + "\"";
        }

        /** Gegenstück: das Programm aus einer Exec-Zeile. */
        String programFromExec (const String& exec)
        {
            const auto s = exec.trim().replace ("\\\\", "\\");
            String out;
            const bool quoted = s.startsWithChar ('"');
            for (auto p = s.getCharPointer() + (quoted ? 1 : 0); ! p.isEmpty(); ++p)
            {
                auto c = *p;
                if (c == '\\' && ! (p + 1).isEmpty()) { ++p; c = *p; }
                else if (quoted ? c == '"' : c == ' ')  break;
                else if (c == '%' && *(p + 1) == '%')   ++p;
                out << String::charToString (c);
            }
            return out;
        }

        String valueOf (const File& entry, const String& key)
        {
            for (auto& line : StringArray::fromLines (entry.loadFileAsString()))
            {
                if (line.startsWithChar ('[') && line != "[Desktop Entry]")
                    break;
                if (line.startsWith (key + "="))
                    return line.fromFirstOccurrenceOf ("=", false, false);
            }
            return {};
        }

        std::vector<File> shortcutFolders (const File& onlyInFolder)
        {
            if (onlyInFolder != File())
                return { onlyInFolder };
            return { startMenuRoot(), File::getSpecialLocation (File::userDesktopDirectory) };
        }
    }

    //==============================================================================
    String assetName (const String& windowsAsset)
    {
        for (auto* ending : { ".vst3.zip", ".zip", ".exe" })
            if (windowsAsset.endsWithIgnoreCase (ending))
                return windowsAsset.dropLastCharacters ((int) std::strlen (ending)) + "-Linux" + (String (ending) == ".exe" ? ".zip" : ending);
        return windowsAsset;
    }

    File programsRoot()     { return home().getChildFile (".local/opt"); }
    File startMenuRoot()    { return xdg ("XDG_DATA_HOME", ".local/share").getChildFile ("applications"); }
    String settingsFolder() { return xdg ("XDG_CONFIG_HOME", ".config").getChildFile ("Faderhaus").getFullPathName(); }

    File downloadsFolder()
    {
        // ~/.config/user-dirs.dirs: XDG_DOWNLOAD_DIR="$HOME/Downloads"
        for (auto& line : StringArray::fromLines (xdg ("XDG_CONFIG_HOME", ".config").getChildFile ("user-dirs.dirs").loadFileAsString()))
            if (line.trim().startsWith ("XDG_DOWNLOAD_DIR="))
            {
                const auto path = line.fromFirstOccurrenceOf ("=", false, false).trim().unquoted().replace ("$HOME", home().getFullPathName());
                if (path.startsWithChar ('/') && File (path) != home())
                    return File (path);
            }
        return home().getChildFile ("Downloads");
    }

    //==============================================================================
    // Nur private Builds speichern einen Token. Ohne Schlüsselbund lieber gar nicht speichern als im Klartext.
    String protectString (const String&)   { return {}; }
    String unprotectString (const String&) { return {}; }

    int getProcessId() { return (int) getpid(); }

    double msSinceProcessStart()
    {
        // Feld 22 in /proc/self/stat: Startzeit in Ticks seit dem Hochfahren (nach dem Namen in Klammern zählen)
        const auto fields = StringArray::fromTokens (File ("/proc/self/stat").loadFileAsString().fromLastOccurrenceOf (")", false, false).trim(), " ", {});
        const auto uptime = File ("/proc/uptime").loadFileAsString().getDoubleValue();
        const auto ticks = (double) sysconf (_SC_CLK_TCK);
        return fields.size() > 19 && ticks > 0 ? jmax (0.0, (uptime - fields[19].getDoubleValue() / ticks) * 1000.0) : 0.0;
    }

    void writeFileVersion (const File& program, const String& version)
    {
        const auto f = versionFile (program);
        if (version.isEmpty())
            f.deleteFile();
        else if (f.loadFileAsString().trim() != version)
            f.replaceWithText (version + "\n");
    }

    String getFileVersion (const File& file)
    {
        if (! file.existsAsFile())
            return {};
        if (const auto v = versionFile (file).loadFileAsString().trim(); v.isNotEmpty())
            return v;

        // VST3: <Name>.vst3/Contents/x86_64-linux/<Name>.so - die Version steht in Contents/Resources/moduleinfo.json
        const auto contents = file.getParentDirectory().getParentDirectory();
        if (file.hasFileExtension (".so") && contents.getFileName() == "Contents")
            return JSON::parse (contents.getChildFile ("Resources").getChildFile ("moduleinfo.json")).getProperty ("Version", {}).toString();
        return {};
    }

    bool isFileInUse (const File& file)
    {
        if (! file.existsAsFile())
            return false;

        // Läuft das Programm (/proc/<pid>/exe) oder hat ein Host das Plugin geladen (/proc/<pid>/maps)? Dieselbe Datei
        // auch über Verknüpfungen: verglichen wird Gerät + Inode. Prozesse anderer Benutzer bleiben unsichtbar.
        struct stat wanted {};
        if (stat (file.getFullPathName().toRawUTF8(), &wanted) != 0)
            return false;

        const auto path = file.getLinkedTarget().getFullPathName();
        for (const auto& entry : RangedDirectoryIterator (File ("/proc"), false, "*", File::findDirectories))
        {
            const auto proc = entry.getFile();
            if (! proc.getFileName().containsOnly ("0123456789"))
                continue;

            struct stat running {};
            if (stat ((proc.getFullPathName() + "/exe").toRawUTF8(), &running) == 0
                && running.st_ino == wanted.st_ino && running.st_dev == wanted.st_dev)
                return true;

            if (file.hasFileExtension (".so") && proc.getChildFile ("maps").loadFileAsString().contains (path))
                return true;
        }
        return false;
    }

    void waitForProcessExit (int processId, int timeoutMs)
    {
        const auto end = Time::getMillisecondCounter() + (uint32) timeoutMs;
        while (kill (processId, 0) == 0 && Time::getMillisecondCounter() < end)
            Thread::sleep (100);
    }

    bool startAfterExit (const File& exe, const String& args)
    {
        return runDetached (waitForThisProcess() + "exec " + shellQuote (exe.getFullPathName()) + " " + args);
    }

    void deleteFolderAfterExit (const File& folder)
    {
        runDetached (waitForThisProcess() + "rm -rf -- " + shellQuote (folder.getFullPathName()));
    }

    //==============================================================================
    // Fensterrahmen, Symbol und Titelleiste kommen von der Desktop-Umgebung
    void setSeamlessCaption (void*, uint32, uint32) {}
    void setWindowIcons (void*, const Image&, const Image&) {}
    bool systemUsesLightTheme() { return ! Desktop::getInstance().isDarkModeActive(); }

    // Admin-Rechte braucht hier nichts: Plugins liegen in ~/.vst3, Programme in ~/.local/opt
    String currentUserSid() { return {}; }
    bool runElevatedAndWait (const File&, const String&, int) { return false; }
    bool grantUserModify (const File&, const String&) { return false; }

    //==============================================================================
    File shortcutTarget (const File& entry)
    {
        const auto path = entry.existsAsFile() ? programFromExec (valueOf (entry, "Exec")) : String();
        return path.startsWithChar ('/') ? File (path) : File();
    }

    bool createShortcut (const File& target, const File& entry, const String& description)
    {
        if (! entry.getParentDirectory().createDirectory().wasOk())
            return false;

        const auto icon = target.getSiblingFile (target.getFileNameWithoutExtension() + ".png");
        const bool isFaderhaus = target.getFileName() == "Faderhaus";
        String s;
        s << "[Desktop Entry]\nType=Application\nVersion=1.0\n"
          << "Name=" << entry.getFileNameWithoutExtension() << "\n"
          << "Comment=" << description << "\n"
          << "Exec=" << execQuote (target.getFullPathName()) << "\n"
          << "Path=" << target.getParentDirectory().getFullPathName() << "\n"
          << "Icon=" << (icon.existsAsFile() ? icon.getFullPathName() : String ("audio-x-generic")) << "\n"
          << "Terminal=false\nCategories=AudioVideo;Audio;\n";
        if (isFaderhaus)
            s << "StartupWMClass=Faderhaus\nActions=uninstall;\n\n[Desktop Action uninstall]\nName=Uninstall\nName[de]=Deinstallieren\n"
              << "Exec=" << execQuote (target.getFullPathName()) << " --uninstall\n";

        entry.deleteFile();
        if (! entry.replaceWithText (s, false, false, "\n"))
            return false;
        entry.setExecutePermission (true);   // auf dem Desktop verlangen das manche Umgebungen
        return true;
    }

    int retargetShortcuts (const File& oldTarget, const File& newTarget, const String& newName, const File& onlyInFolder)
    {
        int changed = 0;
        for (auto& folder : shortcutFolders (onlyInFolder))
            for (auto& f : folder.findChildFiles (File::findFiles, false, "*.desktop"))
                if (shortcutTarget (f) == oldTarget)
                {
                    f.deleteFile();
                    changed += createShortcut (newTarget, folder.getChildFile (newName + shortcutSuffix), newName) ? 1 : 0;
                }
        return changed;
    }

    int refreshShortcuts (const File&, const String&, const StringArray&, const File&) { return 0; }   // frühere Namen gab es hier nie
}

#endif
