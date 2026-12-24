#!/usr/bin/env python3
"""Linux-Anpassung von Vocal Chain und Audio Splitter: apply.py <src> (Ordner mit vocal-chain und audio-splitter).
Das Ergebnis liegt als Patch in linux/patches."""
import os
import shutil
import sys

SRC = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))


def rewrite(path, *pairs):
    path = f'{SRC}/{path}'
    raw = open(path, 'rb').read().decode('utf8')
    crlf = '\r\n' in raw
    s = raw.replace('\r\n', '\n')
    for p in pairs:
        a, b, n = (*p, 1) if len(p) == 2 else p
        assert s.count(a) == n, (path, s.count(a), a[:120])
        s = s.replace(a, b)
    open(path, 'wb').write((s.replace('\n', '\r\n') if crlf else s).encode('utf8'))


def write(path, text):
    open(f'{SRC}/{path}', 'w', encoding='utf8', newline='\n').write(text)


# ---------------------------------------------------------------------------------------------- gemeinsam
for app, button in (('audio-splitter', ('Als Ausgabe einstellen', 'Set as output')), ('vocal-chain', ('Soundeinstellungen öffnen', 'Open sound settings'))):
    for f in ('PulseAudioDevices.h', 'PulseAudioDevices.cpp', 'LinuxTexts.inc'):
        shutil.copy(f'{HERE}/{f}', f'{SRC}/{app}/Source/{f}')

    rewrite(f'{app}/Source/Lang.h', (
        '    return juce::String::fromUTF8 (lang::isGerman() ? german : english);\n',
        '''   #if JUCE_LINUX
    if (const auto* other = lang::linuxText (german))
        return juce::String::fromUTF8 (other);
   #endif
    return juce::String::fromUTF8 (lang::isGerman() ? german : english);
'''), (
        '    /** Gerade wirksame Sprache. */\n    bool isGerman();\n',
        '''    /** Gerade wirksame Sprache. */
    bool isGerman();
   #if ! JUCE_LINUX
    constexpr bool isLinux = false;
   #else
    constexpr bool isLinux = true;
    /** Text, der unter Linux anders lautet (LinuxTexts.inc), in der wirksamen Sprache; sonst nullptr. */
    const char* linuxText (const char* german);
   #endif
'''))
    rewrite(f'{app}/Source/Lang.cpp', (
        '    File sharedSettingsFile()\n    {\n',
        f'''   #if JUCE_LINUX
    const char* linuxText (const char* german)
    {{
        #define LINUX_SOUND_BUTTON_DE "{button[0]}"
        #define LINUX_SOUND_BUTTON_EN "{button[1]}"
        static const std::map<std::string_view, std::pair<const char*, const char*>> table = []
        {{
            struct Entry {{ const char *original, *de, *en; }};
            static const Entry entries[] {{
               #include "LinuxTexts.inc"
            }};
            std::map<std::string_view, std::pair<const char*, const char*>> m;
            for (auto& e : entries)
                m[e.original] = {{ e.de, e.en }};
            return m;
        }}();
        const auto it = table.find (german);
        return it == table.end() ? nullptr : isGerman() ? it->second.first : it->second.second;
    }}
   #endif

    File sharedSettingsFile()
    {{
'''), ('#include "Lang.h"\n', '#include "Lang.h"\n#include <map>\n#include <string_view>\n'))

    name = 'Audio Splitter' if app == 'audio-splitter' else 'Vocal Chain'
    text = open(f'{SRC}/{app}/Source/Background.h', 'rb').read().decode('utf8').replace('\r\n', '\n')
    start = text.index('namespace Autostart\n{')
    end = text.index('\n}\n', start) + 3
    windows = text[start:end]
    rewrite(f'{app}/Source/Background.h', (windows, '#if JUCE_WINDOWS\n' + windows + f'''#else
/** Linux: Eintrag in ~/.config/autostart (freedesktop.org), den alle Desktops beim Anmelden starten. */
namespace Autostart
{{
    inline juce::File entry()
    {{
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("autostart/{name}.desktop");
    }}

    inline juce::String contents()
    {{
        auto path = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        path = path.replace ("\\\\", "\\\\\\\\").replace ("\\"", "\\\\\\"").replace ("`", "\\\\`").replace ("$", "\\\\$").replace ("%", "%%").replace ("\\\\", "\\\\\\\\");
        return "[Desktop Entry]\\nType=Application\\nName={name}\\nExec=\\"" + path + "\\" --background\\nTerminal=false\\nX-GNOME-Autostart-enabled=true\\n";
    }}

    inline bool isEnabled()   {{ return entry().existsAsFile(); }}

    inline bool setEnabled (bool shouldStart)
    {{
        if (! shouldStart)
            return entry().deleteFile();
        return entry().getParentDirectory().createDirectory().wasOk() && entry().replaceWithText (contents(), false, false, "\\n");
    }}

    /** Eintrag zeigt auf eine andere Datei (Umzug): korrigieren, aber nur für die installierte Fassung unter ~/.local/opt. */
    inline void refreshPathIfEnabled()
    {{
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        const auto programs = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".local/opt");
        if (isEnabled() && exe.isAChildOf (programs) && entry().loadFileAsString() != contents())
            setEnabled (true);
    }}
}}
#endif
'''))

CMAKE_AUDIO = '''
# Linux: Ton über PulseAudio/PipeWire (Source/PulseAudioDevices), HTTPS über libcurl
if(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
    foreach(t %s)
        target_sources(${t} PRIVATE Source/PulseAudioDevices.cpp)
        target_link_libraries(${t} PRIVATE PkgConfig::PULSE)
    endforeach()
endif()
'''

# ---------------------------------------------------------------------------------------------- Audio Splitter
A = 'audio-splitter/'
rewrite(A + 'CMakeLists.txt',
        ('        Source/Platform.cpp\n', '        $<IF:$<BOOL:${WIN32}>,Source/Platform.cpp,Source/PlatformLinux.cpp>\n'),
        ('# Test für den Taktausgleich', CMAKE_AUDIO.lstrip('\n') % 'AudioSplitter' + '\n# Test für den Taktausgleich'))

write(A + 'Source/PlatformLinux.cpp', '''#include "Platform.h"
#include "PulseAudioDevices.h"

/** Linux-Gegenstück zu Platform.cpp. Fensterrahmen, Ecken und Verschieben macht die Desktop-Umgebung. */
namespace Platform
{
    juce::String getDefaultOutputName()                                      { return pulse::defaultOutputName(); }
    double getDeviceMixRate (const juce::String& name, bool isOutput)        { return pulse::deviceRate (name, isOutput); }
    void openSoundControlPanel()                                             { pulse::setDefaultOutput ("Audio Splitter Cable"); }
    void startWindowDrag (void*)                                             {}
    void setRoundedCorners (void*)                                           {}
}
''')

rewrite(A + 'Source/SplitterEngine.cpp',
        ('#include "Platform.h"\n', '#include "Platform.h"\n#include "PulseAudioDevices.h"\n'),
        ('    deviceType.reset (AudioIODeviceType::createAudioIODeviceType_WASAPI (WASAPIDeviceMode::shared));\n',
         '''   #if JUCE_LINUX
    // eigener virtueller Ausgang statt "Hi-Fi Cable": was dorthin gespielt wird, verteilt die App
    pulse::createCable ("faderhaus_splitter", "Audio Splitter Cable");
    deviceType = pulse::createDeviceType (true);
   #else
    deviceType.reset (AudioIODeviceType::createAudioIODeviceType_WASAPI (WASAPIDeviceMode::shared));
   #endif
'''),
        ('            o->device->close();\n            o->device = nullptr;\n        }\n}\n',
         '            o->device->close();\n            o->device = nullptr;\n        }\n\n   #if JUCE_LINUX\n    pulse::removeCables();\n   #endif\n}\n'),
        ('    for (auto* preferred : { "Hi-Fi Cable",', '    for (auto* preferred : { "Audio Splitter Cable", "Hi-Fi Cable",'),
        ('        if (looksLikeVirtualCable (n) && ! n.containsIgnoreCase ("VB-Audio Virtual Cable"))\n',
         '        if (looksLikeVirtualCable (n) && ! n.containsIgnoreCase ("VB-Audio Virtual Cable") && ! n.containsIgnoreCase ("Vocal Chain"))\n'),
        ('    const auto a = bracketPart (sourceName), b = bracketPart (outputName);\n',
         '''   #if JUCE_LINUX
    if (sourceName == pulse::monitorNameOf (outputName))
        return true;   // die Quelle hört genau diesen Ausgang mit
   #endif

    const auto a = bracketPart (sourceName), b = bracketPart (outputName);
'''),
        ('''    if (deviceType == nullptr || demo != nullptr)
        return;

    bool changed = false;
''', '''    if (deviceType == nullptr || demo != nullptr)
        return;

   #if JUCE_LINUX
    // Sounddienst kam erst später oder wurde neu gestartet: Ausgang wieder anlegen
    if (! deviceType->getDeviceNames (false).contains ("Audio Splitter Cable")
        && pulse::createCable ("faderhaus_splitter", "Audio Splitter Cable"))
        deviceType->scanForDevices();
   #endif

    bool changed = false;
'''))

rewrite(A + 'Source/MainComponent.cpp',
        ('getBoolValue ("closeToTray", true)', 'getBoolValue ("closeToTray", ! lang::isLinux)'),
        ('                                    L ("Kabel herunterladen", "Download cable"), appIcons::external,\n                                    [] { URL (downloadUrl).launchInDefaultBrowser(); });\n',
         '''                                    L ("Kabel herunterladen", "Download cable"),
                                   #if JUCE_LINUX
                                    appIcons::retry, [this] { engine.retrySource(); });
                                   #else
                                    appIcons::external, [] { URL (downloadUrl).launchInDefaultBrowser(); });
                                   #endif
'''),
        ('            for (auto* b : { &download, &sound })\n                addAndMakeVisible (b);\n',
         '            for (auto* b : { &download, &sound })\n                addAndMakeVisible (b);\n           #if JUCE_LINUX\n            download.setVisible (false);   // den virtuellen Ausgang legt die App selbst an\n           #endif\n'),
        ('    closeButton.onClick = [this] { if (onClose) onClose(); };\n',
         '    closeButton.onClick = [this] { if (onClose) onClose(); };\n   #if JUCE_LINUX\n    minimiseButton.setVisible (false);   // Titelleiste kommt von der Desktop-Umgebung\n    closeButton.setVisible (false);\n   #endif\n'))

rewrite(A + 'Source/Main.cpp',
        ('''        setUsingNativeTitleBar (false);
        setTitleBarHeight (0);
''', '''       #if JUCE_LINUX
        setUsingNativeTitleBar (true);
       #else
        setUsingNativeTitleBar (false);
        setTitleBarHeight (0);
       #endif
'''),
        ('exe.getSiblingFile (exe.getFileNameWithoutExtension() + ".old.exe").deleteFile();',
         'exe.getSiblingFile (exe.getFileNameWithoutExtension() + (lang::isLinux ? ".old" : ".old.exe")).deleteFile();'),
        ('        options.osxLibrarySubFolder', '''       #if JUCE_LINUX
        options.folderName = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (options.folderName).getFullPathName();   // ~/.config
       #endif
        options.osxLibrarySubFolder'''),
        ('getBoolValue ("closeToTray", true)', 'getBoolValue ("closeToTray", ! lang::isLinux)'))   # GNOME zeigt kein Symbol neben der Uhr

# ---------------------------------------------------------------------------------------------- Vocal Chain
V = 'vocal-chain/'
rewrite(V + 'CMakeLists.txt',
        ('    NEEDS_CURL FALSE)\n', '    NEEDS_CURL ${VC_LINUX})\n'),
        ('juce_add_gui_app(VocalChainHost\n', 'set(VC_LINUX FALSE)\nif(UNIX AND NOT APPLE)\n    set(VC_LINUX TRUE)\nendif()\n\njuce_add_gui_app(VocalChainHost\n'),
        ('        Source/Platform.cpp\n', '        $<IF:$<BOOL:${WIN32}>,Source/Platform.cpp,Source/PlatformLinux.cpp>\n'),
        ('        JUCE_USE_CURL=0\n        JUCE_PLUGINHOST_VST3=1\n', '        JUCE_USE_CURL=$<BOOL:${VC_LINUX}>\n        JUCE_LOAD_CURL_SYMBOLS_LAZILY=1\n        JUCE_PLUGINHOST_VST3=1\n        JUCE_PLUGINHOST_LADSPA=0\n'),
        ('        JUCE_ASIO=1\n', '        JUCE_ASIO=$<BOOL:${WIN32}>\n'),
        ('# --- Prüfung der Zweisprachigkeit', CMAKE_AUDIO.lstrip('\n') % 'VocalChainHost VocalChainRoutingTest' + '\n# --- Prüfung der Zweisprachigkeit'))

write(V + 'Source/PlatformLinux.cpp', '''#include "Platform.h"

#include <unistd.h>

/** Linux-Gegenstück zu Platform.cpp. */
namespace Platform
{
    // Einen Token gibt es nur in alten Windows-Einstellungen; im Klartext speichern wir nichts
    juce::String protectString (const juce::String&)     { return {}; }
    juce::String unprotectString (const juce::String&)   { return {}; }
    int getProcessId()                                   { return (int) getpid(); }
}
''')

rewrite(V + 'Source/AudioEngine.cpp',
        ('#include "Lang.h"\n', '#include "Lang.h"\n#include "PulseAudioDevices.h"\n'),
        ('    const String sharedType ("Windows Audio"), exclusiveType ("Windows Audio (Exclusive Mode)");\n',
         '''   #if JUCE_LINUX
    const String sharedType (pulse::typeName), exclusiveType;   // exklusiv gibt es nicht (und braucht es nicht, siehe unten)
   #else
    const String sharedType ("Windows Audio"), exclusiveType ("Windows Audio (Exclusive Mode)");
   #endif
'''),
        ('    // --- Treiber (Eingang; Ausgang nur zum Abhören über den Treiber) ---\n',
         '''   #if JUCE_LINUX
    // Eigener Ausgang "Vocal Chain Cable" und dazu das Mikrofon "Vocal Chain" für Discord, OBS usw. - statt VB-CABLE.
    pulse::createCable ("faderhaus_vocalchain", "Vocal Chain Cable", "Vocal Chain");
    for (auto* m : { &mainDevice, &micOut.device, &monitorOut.device })
        m->addAudioDeviceType (pulse::createDeviceType (false));
    // JACK zusätzlich als Treiber für kleinste Latenz (läuft auch über PipeWire)
    if (auto* jack = AudioIODeviceType::createAudioIODeviceType_JACK())
        mainDevice.addAudioDeviceType (std::unique_ptr<AudioIODeviceType> (jack));
   #endif

    // --- Treiber (Eingang; Ausgang nur zum Abhören über den Treiber) ---
'''),
        ('    mainDevice.removeAudioCallback (this);\n    mainDevice.closeAudioDevice();\n}\n',
         '    mainDevice.removeAudioCallback (this);\n    mainDevice.closeAudioDevice();\n\n   #if JUCE_LINUX\n    pulse::removeCables();\n   #endif\n}\n'),
        ('            if (n.startsWithIgnoreCase ("CABLE Input"))\n', '            if (n.startsWithIgnoreCase (lang::isLinux ? "Vocal Chain Cable" : "CABLE Input"))\n'),
        ('        if (tryExclusive && ! exclusive)\n', '        if (tryExclusive && (! exclusive || exclusiveType.isEmpty()))\n'),
        ('    if (micOutName.isNotEmpty() && micOut.running.load() && ! micOutIsExclusive)\n',
         '    // Linux: das eigene Kabel ist nie der Desktop-Ton, geteilt ist dort in Ordnung\n    if (! lang::isLinux && micOutName.isNotEmpty() && micOut.running.load() && ! micOutIsExclusive)\n'))

rewrite(V + 'Source/MainComponent.cpp',
        ('    // Nur Rechtecke vergleichen (kein contains/hitTest', '''    if (lang::isLinux)
        return WindowPart::none;   // Titelleiste kommt von der Desktop-Umgebung

    // Nur Rechtecke vergleichen (kein contains/hitTest'''),
        ('    fh::paint::windowButtons (g, getLocalBounds()', '''    if (! lang::isLinux)
        fh::paint::windowButtons (g, getLocalBounds()'''),
        ('.withTrimmedRight (2 * AM::winBtnW + 20)', '.withTrimmedRight (lang::isLinux ? 14 : 2 * AM::winBtnW + 20)'))

rewrite(V + 'Source/FaderhausLink.cpp',
        ('#include "FaderhausLink.h"\n', '#include "FaderhausLink.h"\n#include "Lang.h"\n'),
        ('        return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("PluginLauncher");\n',
         '        return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (lang::isLinux ? "Faderhaus" : "PluginLauncher");\n'),
        ('        const auto programs = File::getSpecialLocation (File::windowsLocalAppData).getChildFile ("Programs");\n        for (auto* path : { "Faderhaus/Faderhaus.exe", "Plugin Launcher/Plugin Launcher.exe" })\n',
         '''       #if JUCE_LINUX
        const auto programs = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/opt");
        for (auto* path : { "Faderhaus/Faderhaus" })
       #else
        const auto programs = File::getSpecialLocation (File::windowsLocalAppData).getChildFile ("Programs");
        for (auto* path : { "Faderhaus/Faderhaus.exe", "Plugin Launcher/Plugin Launcher.exe" })
       #endif
'''))

rewrite(V + 'Source/Main.cpp',
        ('getBoolValue ("closeToTray", true)', 'getBoolValue ("closeToTray", ! lang::isLinux)'),
        ('        setUsingNativeTitleBar (false);\n        setTitleBarHeight (0);\n',
         '       #if JUCE_LINUX\n        setUsingNativeTitleBar (true);   // Rahmen und Knöpfe macht die Desktop-Umgebung\n       #else\n        setUsingNativeTitleBar (false);\n        setTitleBarHeight (0);\n       #endif\n'),
        ('        options.osxLibrarySubFolder', '''       #if JUCE_LINUX
        options.folderName = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (options.folderName).getFullPathName();   // ~/.config
       #endif
        options.osxLibrarySubFolder'''))

VST2 = '''        for (auto* dir : { "C:\\\\Program Files\\\\VSTPlugins", "C:\\\\Program Files\\\\Common Files\\\\VST2",
                           "C:\\\\Program Files\\\\Steinberg\\\\VSTPlugins", "C:\\\\Program Files\\\\Common Files\\\\Steinberg\\\\VST2" })
'''
rewrite(V + 'Source/SettingsComponent.cpp',
        ('getBoolValue ("closeToTray", true)', 'getBoolValue ("closeToTray", ! lang::isLinux)'),
        (VST2, '       #if JUCE_LINUX\n        for (const auto& dir : linuxVst2Folders())\n       #else\n' + VST2 + '       #endif\n', 2),
        ('    /** Erste VST2-Suche:', '''   #if JUCE_LINUX
    StringArray linuxVst2Folders()
    {
        return { File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst").getFullPathName(),
                 "/usr/lib/vst", "/usr/local/lib/vst", "/usr/lib/lxvst" };
    }
   #endif

    String defaultVst3Folder()
    {
       #if JUCE_LINUX
        return File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3").getFullPathName();
       #else
        return "C:\\\\Program Files\\\\Common Files\\\\VST3";
       #endif
    }

    /** Erste VST2-Suche:'''),
        ('"*.vst3;*.dll"', 'lang::isLinux ? "*.vst3;*.so" : "*.vst3;*.dll"'),
        ('containsIgnoreCase (".vst3\\\\")', 'containsIgnoreCase (".vst3" + File::getSeparatorString())'),
        ('f.hasFileExtension ("dll")', 'f.hasFileExtension (lang::isLinux ? "so" : "dll")'),
        ('props.getValue ("lastScanFolder", "C:\\\\Program Files\\\\Common Files\\\\VST3")', 'props.getValue ("lastScanFolder", defaultVst3Folder())'),
        ('props.getValue ("lastScanFolder", "C:\\\\Program Files")', 'props.getValue ("lastScanFolder", lang::isLinux ? defaultVst3Folder() : String ("C:\\\\Program Files"))'),
        ('        windowsSoundButton.onClick = [] { File ("C:\\\\Windows\\\\System32\\\\control.exe").startAsProcess ("mmsys.cpl"); };\n',
         '''       #if JUCE_LINUX
        windowsSoundButton.onClick = []
        {
            // die Soundeinstellungen des jeweiligen Desktops, sonst pavucontrol
            File ("/bin/sh").startAsProcess ("-c 'pavucontrol || gnome-control-center sound || systemsettings kcm_pulseaudio || cinnamon-settings sound'");
        };
       #else
        windowsSoundButton.onClick = [] { File ("C:\\\\Windows\\\\System32\\\\control.exe").startAsProcess ("mmsys.cpl"); };
       #endif
'''),
        ('                    const int extra = 12 + AM::switchH + (problem', '                    const int extra = (lang::isLinux ? 0 : 12 + AM::switchH) + (problem'),
        ('                        r.removeFromTop (12);\n                        exclusiveToggle.setButtonText',
         '                       #if ! JUCE_LINUX   // dort gibt es "exklusiv" nicht\n                        r.removeFromTop (12);\n                        exclusiveToggle.setButtonText'),
        ('fh::FhLookAndFeel::toggleWidth (exclusiveToggle))));\n', 'fh::FhLookAndFeel::toggleWidth (exclusiveToggle))));\n                       #endif\n'),
        ('        micInfo = AudioEngine::looksLikeVirtualCable (mic) && mic.containsIgnoreCase ("CABLE Input")\n',
         '''        if (lang::isLinux && mic == "Vocal Chain Cable")
        {
            micInfo = L ("In Discord, OBS usw. als Mikrofon „{0}“ wählen.", "In Discord, OBS etc. choose “{0}” as the microphone.").replace ("{0}", "Vocal Chain");
        }
        else
        micInfo = AudioEngine::looksLikeVirtualCable (mic) && mic.containsIgnoreCase ("CABLE Input")
'''))

rewrite(V + 'Source/UpdateChecker.cpp',
        ('        return exe.getSiblingFile (exe.getFileNameWithoutExtension() + ".old.exe");\n',
         '        return exe.getSiblingFile (exe.getFileNameWithoutExtension() + (lang::isLinux ? ".old" : ".old.exe"));\n'),
        ('            if (name.endsWithIgnoreCase (".exe"))\n', '            if (name.endsWithIgnoreCase (lang::isLinux ? "-Linux.zip" : ".exe"))\n'),
        ('+ ".new.exe");', '+ (lang::isLinux ? ".new" : ".new.exe"));'),
        ('''    if ((r.assetSize > 0 && target.getSize() != r.assetSize) || header[0] != 'M' || header[1] != 'Z')
''', '''   #if JUCE_LINUX
    // Die Release-Datei ist ein Zip: das Programm herausholen und an die Stelle des Zips legen
    const auto unpackProgram = [&]
    {
        const auto folder = target.getSiblingFile (target.getFileName() + ".unpacked");
        folder.deleteRecursively();
        bool ok = false;
        {
            ZipFile zip (target);
            ok = zip.getNumEntries() > 0 && zip.uncompressTo (folder, true).wasOk();
        }
        const auto found = folder.findChildFiles (File::findFiles, true, exe.getFileName());
        ok = ok && ! found.isEmpty() && target.deleteFile() && found[0].moveFileTo (target) && target.setExecutePermission (true);
        folder.deleteRecursively();
        return ok;
    };

    if ((r.assetSize > 0 && target.getSize() != r.assetSize) || header[0] != 'P' || header[1] != 'K' || ! unpackProgram())
   #else
    if ((r.assetSize > 0 && target.getSize() != r.assetSize) || header[0] != 'M' || header[1] != 'Z')
   #endif
'''),
        ('    // Neue Version starten, sobald diese hier beendet ist (Audiogeräte müssen frei sein).\n',
         '''   #if JUCE_LINUX
    // Faderhaus liest die Version aus der kleinen Datei neben dem Programm
    if (const auto note = exe.getSiblingFile ("." + exe.getFileName() + ".version"); note.existsAsFile())
        note.replaceWithText (getRelease().version + "\\n");

    // Neue Version starten, sobald diese hier beendet ist (eigene Sitzung, überlebt das Ende der App)
    const auto quoted = "'" + exe.getFullPathName().replace ("'", "'\\\\''") + "'";
    const auto script = "i=0; while kill -0 " + String (Platform::getProcessId()) + " 2>/dev/null && [ $i -lt 150 ]; do sleep 0.2; i=$((i+1)); done; exec " + quoted;
    ChildProcess helper;
    const bool started = helper.start (StringArray { "/bin/sh", "-c", "setsid /bin/sh -c \\"$0\\" >/dev/null 2>&1 &", script }, 0)
                      && helper.waitForProcessToFinish (5000);
    if (! started)
        setState (State::error, L ("Update installiert. Bitte die App einmal selbst neu starten.", "Update installed. Please restart the app yourself once."));
    else
    {
        Logger::writeToLog ("Update installiert, Neustart");
        JUCEApplicationBase::quit();
    }
   #else
    // Neue Version starten, sobald diese hier beendet ist (Audiogeräte müssen frei sein).
'''),
        ('    Logger::writeToLog ("Update installiert, Neustart");\n    JUCEApplicationBase::quit();\n}\n',
         '    Logger::writeToLog ("Update installiert, Neustart");\n    JUCEApplicationBase::quit();\n   #endif\n}\n'))
print('ok')
