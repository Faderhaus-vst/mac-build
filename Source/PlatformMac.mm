#include "Platform.h"

#if JUCE_MAC

#include <juce_gui_basics/juce_gui_basics.h>
#import <AppKit/AppKit.h>   // vor "using namespace juce", sonst ist Point mehrdeutig
#import <Foundation/Foundation.h>
#include <libproc.h>
#include <signal.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace juce;

/** macOS-Gegenstück zu Platform.cpp. Programme sind Ordner ("X.app"); "Programmdatei" heißt hier immer die Datei darin
    (X.app/Contents/MacOS/X), ersetzt und gelöscht wird das ganze Bundle (bundleOf). Alles ohne Admin-Rechte. */
namespace Platform
{
    namespace
    {
        File home() { return File::getSpecialLocation (File::userHomeDirectory); }

        String shellQuote (const String& s) { return "'" + s.replace ("'", "'\\''") + "'"; }

        /** Befehl für die Shell, losgelöst von diesem Prozess: läuft weiter, wenn Faderhaus beendet ist. */
        bool runDetached (const String& command)
        {
            // vor fork() alles bereitlegen: danach sind im Kindprozess nur einfache Systemaufrufe erlaubt
            const auto utf8 = command.toStdString();
            const auto child = fork();
            if (child < 0)
                return false;
            if (child == 0)
            {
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

        bool run (const StringArray& command, int timeoutMs = 120000)
        {
            ChildProcess p;
            return p.start (command, 0) && p.waitForProcessToFinish (timeoutMs) && p.getExitCode() == 0;
        }

        String waitForThisProcess()
        {
            return "i=0; while kill -0 " + String (getProcessId()) + " 2>/dev/null && [ $i -lt 150 ]; do sleep 0.2; i=$((i+1)); done; ";
        }

        String openCommand (const File& exe, const String& args)
        {
            return "/usr/bin/open " + shellQuote (bundleOf (exe).getFullPathName()) + (args.isNotEmpty() ? " --args " + args : String());
        }
    }

    //==============================================================================
    String assetName (const String& windowsAsset)
    {
        for (auto* ending : { ".vst3.zip", ".zip", ".exe" })
            if (windowsAsset.endsWithIgnoreCase (ending))
                return windowsAsset.dropLastCharacters ((int) std::strlen (ending)) + "-Mac" + (String (ending) == ".exe" ? ".zip" : ending);
        return windowsAsset;
    }

    File programsRoot()     { return home().getChildFile ("Applications"); }
    File startMenuRoot()    { return programsRoot(); }
    String settingsFolder() { return home().getChildFile ("Library/Application Support/Faderhaus").getFullPathName(); }
    File downloadsFolder()  { return home().getChildFile ("Downloads"); }

    File bundleOf (const File& program)
    {
        for (auto f = program; f != f.getParentDirectory(); f = f.getParentDirectory())
            if (f.hasFileExtension (".app;.vst3;.component"))
                return f;
        return program;
    }

    bool unpack (const File& zip, const File& folder)
    {
        // ditto statt JUCE: erhält Ausführungsrechte und Verknüpfungen, sonst wäre die Signatur kaputt
        return folder.createDirectory().wasOk()
            && run ({ "/usr/bin/ditto", "-x", "-k", zip.getFullPathName(), folder.getFullPathName() });
    }

    bool copyBundle (const File& from, const File& to)
    {
        if (to.exists() || ! to.getParentDirectory().createDirectory().wasOk()
             || ! run ({ "/usr/bin/ditto", from.getFullPathName(), to.getFullPathName() }))
            return false;
        // Der Benutzer hat diese App schon freigegeben (sie läuft ja): die Kopie fragt nicht noch einmal
        run ({ "/usr/bin/xattr", "-dr", "com.apple.quarantine", to.getFullPathName() });
        return true;
    }

    bool launch (const File& program, const String& args)
    {
        if (! program.existsAsFile())
            return false;
        // Mit Argumenten direkt: "open" reicht sie an eine schon laufende App nicht weiter
        if (args.isNotEmpty())
            return runDetached (shellQuote (program.getFullPathName()) + " " + args + " >/dev/null 2>&1");
        return run ({ "/usr/bin/open", bundleOf (program).getFullPathName() }, 20000);
    }

    //==============================================================================
    // Nur private Builds speichern einen Token: lieber gar nicht speichern als im Klartext.
    String protectString (const String&)   { return {}; }
    String unprotectString (const String&) { return {}; }

    int getProcessId() { return (int) getpid(); }

    double msSinceProcessStart()
    {
        struct kinfo_proc info {};
        size_t size = sizeof (info);
        int query[] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid() };
        if (sysctl (query, 4, &info, &size, nullptr, 0) != 0 || size == 0)
            return 0.0;
        const auto start = info.kp_proc.p_starttime;
        return jmax (0.0, (double) Time::currentTimeMillis() - ((double) start.tv_sec * 1000.0 + start.tv_usec / 1000.0));
    }

    // Die Version steht in der Info.plist; ins signierte Bundle schreiben wir nie etwas dazu
    void writeFileVersion (const File&, const String&) {}

    String getFileVersion (const File& file)
    {
        const auto plist = bundleOf (file).getChildFile ("Contents/Info.plist");
        if (! plist.existsAsFile())
            return {};
        @autoreleasepool
        {
            NSDictionary* info = [NSDictionary dictionaryWithContentsOfFile: [NSString stringWithUTF8String: plist.getFullPathName().toRawUTF8()]];
            id version = [info objectForKey: @"CFBundleShortVersionString"];
            return [version isKindOfClass: [NSString class]] ? String::fromUTF8 ([(NSString*) version UTF8String]) : String();
        }
    }

    bool isFileInUse (const File& file)
    {
        if (! file.existsAsFile())
            return false;

        // Wer hat die Datei offen oder in den Speicher geladen (laufendes Programm, Plugin in einer DAW)?
        // Prozesse anderer Benutzer bleiben unsichtbar.
        const auto path = file.getLinkedTarget().getFullPathName();
        std::vector<pid_t> pids (4096);
        return proc_listpidspath (PROC_ALL_PIDS, 0, path.toRawUTF8(), PROC_LISTPIDSPATH_EXCLUDE_EVTONLY,
                                  pids.data(), (int) (pids.size() * sizeof (pid_t))) > 0;
    }

    void waitForProcessExit (int processId, int timeoutMs)
    {
        const auto end = Time::getMillisecondCounter() + (uint32) timeoutMs;
        while (kill (processId, 0) == 0 && Time::getMillisecondCounter() < end)
            Thread::sleep (100);
    }

    bool startAfterExit (const File& exe, const String& args)
    {
        return runDetached (waitForThisProcess() + openCommand (exe, args));
    }

    void deleteFolderAfterExit (const File& folder)
    {
        runDetached (waitForThisProcess() + "rm -rf -- " + shellQuote (folder.getFullPathName()));
    }

    //==============================================================================
    // Fensterrahmen, Symbol und Titelleiste kommen von macOS
    void setSeamlessCaption (void*, uint32, uint32) {}
    void setWindowIcons (void*, const Image&, const Image&) {}
    bool systemUsesLightTheme() { return ! Desktop::getInstance().isDarkModeActive(); }

    // Admin-Rechte braucht hier nichts: Plugins liegen in ~/Library/Audio/Plug-Ins, Programme in ~/Applications
    String currentUserSid() { return {}; }
    bool runElevatedAndWait (const File&, const String&, int) { return false; }
    bool grantUserModify (const File&, const String&) { return false; }

    // Verknüpfungen braucht macOS nicht: Spotlight findet alles in den Programme-Ordnern
    File shortcutTarget (const File&) { return {}; }
    bool createShortcut (const File&, const File&, const String&) { return true; }
    int retargetShortcuts (const File&, const File&, const String&, const File&) { return 0; }
    int refreshShortcuts (const File&, const String&, const StringArray&, const File&) { return 0; }
}

//==============================================================================
namespace Platform
{
    Image captureWindow (void* handle)
    {
        auto* view = (NSView*) handle;
        if (view == nil)
            return {};
        auto* rep = [view bitmapImageRepForCachingDisplayInRect: view.bounds];
        if (rep == nil)
            return {};
        [view cacheDisplayInRect: view.bounds toBitmapImageRep: rep];
        auto* png = [rep representationUsingType: NSBitmapImageFileTypePNG properties: @{}];
        return png != nil ? ImageFileFormat::loadFrom (png.bytes, (size_t) png.length) : Image();
    }

    void setWindowBehind (void* handle, bool behind)
    {
        auto* window = ((NSView*) handle).window;
        if (behind) [window orderBack: nil];
        else        [window orderFrontRegardless];
    }
}

#endif
