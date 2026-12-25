#!/usr/bin/env python3
"""macOS-Anpassung von Vocal Chain und Audio Splitter: apps.py <Ordner eines der beiden Produkte>, NACH linux/patches/<id>.patch.

macOS hat wie Windows kein eingebautes virtuelles Kabel; die Rolle von VB-CABLE bzw. Hi-Fi Cable übernimmt BlackHole
(kostenlos): "BlackHole 2ch" für Audio Splitter, "BlackHole 16ch" für Vocal Chain. Ein Kabel ist dort EIN Gerät mit Ein- und
Ausgang gleichen Namens. Der Ton läuft über CoreAudio (JUCE)."""
import os, re, sys

root = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))
splitter = os.path.exists(os.path.join(root, 'Source/SplitterEngine.cpp'))
name = 'Audio Splitter' if splitter else 'Vocal Chain'
label = 'com.faderhaus.' + ('audiosplitter' if splitter else 'vocalchain')

if os.path.exists(os.path.join(root, 'Source/PlatformMac.mm')):
    print(name, 'ist schon angepasst'); sys.exit()

def edit(path, *pairs):
    full = os.path.join(root, path)
    s = open(full, encoding='utf8', newline='').read().replace('\r\n', '\n')
    for p in pairs:
        a, b, n = (*p, 1) if len(p) == 2 else p
        if s.count(a) != n:
            sys.exit(f'{name}, {path}: {s.count(a)}x statt {n}x: {a[:100]!r}')
        s = s.replace(a, b)
    open(full, 'w', encoding='utf8', newline='\n').write(s)

UNIX = 'lang::isLinux || lang::isMac'

# ---------------------------------------------------------------- beide Apps
edit('Source/Lang.h',
     ('   #if ! JUCE_LINUX\n    constexpr bool isLinux = false;\n   #else\n    constexpr bool isLinux = true;\n',
      '   #if JUCE_MAC\n    constexpr bool isMac = true;\n   #else\n    constexpr bool isMac = false;\n   #endif\n'
      '   #if JUCE_LINUX\n    constexpr bool isLinux = true;\n   #else\n    constexpr bool isLinux = false;\n   #endif\n   #if JUCE_LINUX || JUCE_MAC\n'),
     ('   #if JUCE_LINUX\n    if (const auto* other', '   #if JUCE_LINUX || JUCE_MAC\n    if (const auto* other'))
edit('Source/Lang.cpp',
     ('   #if JUCE_LINUX\n    const char* linuxText', '   #if JUCE_LINUX || JUCE_MAC\n    const char* linuxText'),
     ('               #include "LinuxTexts.inc"\n', '              #if JUCE_MAC\n               #include "MacTexts.inc"\n              #else\n               #include "LinuxTexts.inc"\n              #endif\n'))
with open(os.path.join(HERE, 'files/MacTexts.inc'), encoding='utf8') as f:
    open(os.path.join(root, 'Source/MacTexts.inc'), 'w', encoding='utf8', newline='\n').write(f.read())
with open(os.path.join(HERE, 'files/AppPlatformMac.mm'), encoding='utf8') as f:
    text = f.read()
    open(os.path.join(root, 'Source/PlatformMac.mm'), 'w', encoding='utf8', newline='\n').write(('#define FH_AUDIO_SPLITTER 1\n' if splitter else '') + text)

edit('Source/Background.h',
     ('        setIconImage (image, image);' + chr(10), '''       #if JUCE_MAC
        // Menüleiste: macOS färbt das Symbol selbst und zählt nur die Deckkraft - das helle Zeichen auf dunkler Fläche wird zur Maske
        juce::Image mask (juce::Image::ARGB, image.getWidth(), image.getHeight(), true);
        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
            {
                const auto c = image.getPixelAt (x, y);
                mask.setPixelAt (x, y, juce::Colours::black.withAlpha (juce::jlimit (0.0f, 1.0f, (c.getPerceivedBrightness() - 0.35f) * 2.0f) * c.getFloatAlpha()));
            }
        setIconImage (image, mask);
       #else
        setIconImage (image, image);
       #endif
'''),
     ('#else\n/** Linux: Eintrag', '''#elif JUCE_MAC
/** macOS: ein LaunchAgent des Benutzers, startet die App beim Anmelden. */
namespace Autostart
{
    inline juce::File entry()
    {
        return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/LaunchAgents/%s.plist");
    }

    inline juce::String contents()
    {
        const auto path = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName()
                              .replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;");
        return "<?xml version=\\"1.0\\" encoding=\\"UTF-8\\"?>\\n"
               "<!DOCTYPE plist PUBLIC \\"-//Apple//DTD PLIST 1.0//EN\\" \\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\\">\\n"
               "<plist version=\\"1.0\\">\\n<dict>\\n    <key>Label</key><string>%s</string>\\n"
               "    <key>ProgramArguments</key><array><string>" + path + "</string><string>--background</string></array>\\n"
               "    <key>RunAtLoad</key><true/>\\n</dict>\\n</plist>\\n";
    }

    inline bool isEnabled()   { return entry().existsAsFile(); }

    inline bool setEnabled (bool shouldStart)
    {
        if (! shouldStart)
            return entry().deleteFile();
        return entry().getParentDirectory().createDirectory().wasOk() && entry().replaceWithText (contents(), false, false, "\\n");
    }

    /** Eintrag zeigt auf eine andere Datei (Umzug): korrigieren, aber nur für eine App in einem Programme-Ordner. */
    inline void refreshPathIfEnabled()
    {
        const auto app = juce::File::getSpecialLocation (juce::File::currentApplicationFile);
        if (isEnabled() && app.getParentDirectory().getFileName() == "Applications" && entry().loadFileAsString() != contents())
            setEnabled (true);
    }
}
#else
/** Linux: Eintrag''' % (label, label)))

edit('Source/Main.cpp',
     ('       #if JUCE_LINUX\n        setUsingNativeTitleBar (true);', '       #if JUCE_LINUX || JUCE_MAC\n        setUsingNativeTitleBar (true);'),
     ('getBoolValue ("closeToTray", ! lang::isLinux)', f'getBoolValue ("closeToTray", ! ({UNIX}))'))

MIC = '''    BUNDLE_ID "%s"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "%s"
''' % (label, 'Audio Splitter records the virtual cable your Mac plays to.' if splitter
              else 'Vocal Chain processes your microphone with your plugins.')
edit('CMakeLists.txt',
     (f'    PRODUCT_NAME "{name}"\n', f'    PRODUCT_NAME "{name}"\n' + MIC),
     ('        $<IF:$<BOOL:${WIN32}>,Source/Platform.cpp,Source/PlatformLinux.cpp>\n', '        ${FH_PLATFORM_SOURCE}\n'),
     ('add_subdirectory(libs/JUCE)\n', '''add_subdirectory(libs/JUCE)
if(APPLE)
    enable_language(OBJCXX)
    set(FH_PLATFORM_SOURCE Source/PlatformMac.mm)
elseif(WIN32)
    set(FH_PLATFORM_SOURCE Source/Platform.cpp)
else()
    set(FH_PLATFORM_SOURCE Source/PlatformLinux.cpp)
endif()
'''))

# ---------------------------------------------------------------- Audio Splitter
if splitter:
    edit('Source/SplitterEngine.cpp',
         ('    deviceType = pulse::createDeviceType (true);\n   #else\n',
          '    deviceType = pulse::createDeviceType (true);\n   #elif JUCE_MAC\n    deviceType.reset (AudioIODeviceType::createAudioIODeviceType_CoreAudio());\n   #else\n'),
         ('for (auto* preferred : { "Audio Splitter Cable", "Hi-Fi Cable",', 'for (auto* preferred : { "Audio Splitter Cable", "BlackHole 2ch", "Hi-Fi Cable",'),
         ('! n.containsIgnoreCase ("Vocal Chain"))', '! n.containsIgnoreCase ("Vocal Chain") && ! n.containsIgnoreCase ("BlackHole 16ch"))'),
         ('    const auto a = bracketPart (sourceName), b = bracketPart (outputName);\n',
          '    if (lang::isMac && sourceName == outputName)\n        return true;   // ein Kabel ist dort ein Gerät mit beiden Seiten\n\n'
          '    const auto a = bracketPart (sourceName), b = bracketPart (outputName);\n'))
    edit('Source/MainComponent.cpp',
         ('const String downloadUrl = "https://vb-audio.com/Cable/";', 'const String downloadUrl = lang::isMac ? "https://existential.audio/blackhole/" : "https://vb-audio.com/Cable/";'),
         ('getBoolValue ("closeToTray", ! lang::isLinux)', f'getBoolValue ("closeToTray", ! ({UNIX}))'),
         ('   #if JUCE_LINUX\n    minimiseButton.setVisible (false);', '   #if JUCE_LINUX || JUCE_MAC\n    minimiseButton.setVisible (false);'))
    edit('Source/Main.cpp',
         ('exe.getSiblingFile (exe.getFileNameWithoutExtension() + (lang::isLinux ? ".old" : ".old.exe")).deleteFile();',
          'if (! lang::isMac)\n            exe.getSiblingFile (exe.getFileNameWithoutExtension() + (lang::isLinux ? ".old" : ".old.exe")).deleteFile();'))

# ---------------------------------------------------------------- Vocal Chain
else:
    edit('Source/AudioEngine.cpp',
         ('   #else\n    const String sharedType ("Windows Audio")', '   #elif JUCE_MAC\n    const String sharedType ("CoreAudio"), exclusiveType;\n   #else\n    const String sharedType ("Windows Audio")'),
         ('            if (n.startsWithIgnoreCase (lang::isLinux ? "Vocal Chain Cable" : "CABLE Input"))\n                micName = n;\n',
          '            if (n.startsWithIgnoreCase (lang::isLinux ? "Vocal Chain Cable" : lang::isMac ? "BlackHole" : "CABLE Input"))\n'
          '                if (! lang::isMac || micName.isEmpty() || n.containsIgnoreCase ("16ch"))   // "2ch" ist für Audio Splitter gedacht\n                    micName = n;\n'),
         ('if (! lang::isLinux && micOutName.isNotEmpty() && micOut.running', f'if (! ({UNIX}) && micOutName.isNotEmpty() && micOut.running'))
    edit('Source/FaderhausLink.cpp',
         ('getChildFile (lang::isLinux ? "Faderhaus" : "PluginLauncher")', f'getChildFile ({UNIX} ? "Faderhaus" : "PluginLauncher")'),
         ('        for (auto* path : { "Faderhaus/Faderhaus" })\n       #else\n', '''        for (auto* path : { "Faderhaus/Faderhaus" })
       #elif JUCE_MAC
        if (const File shared ("/Applications/Faderhaus.app/Contents/MacOS/Faderhaus"); shared.existsAsFile())
            return shared;
        const auto programs = File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Applications");
        for (auto* path : { "Faderhaus.app/Contents/MacOS/Faderhaus" })
       #else
'''),
         ('return program.existsAsFile() && program.startAsProcess ("--page settings");', '''if (! program.existsAsFile())
            return false;
       #if JUCE_MAC
        ChildProcess opener;   // startAsProcess würde die Datei im Terminal öffnen
        return opener.start (StringArray { "/usr/bin/open", program.getParentDirectory().getParentDirectory().getParentDirectory().getFullPathName(),
                                           "--args", "--page", "settings" }) && opener.waitForProcessToFinish (10000);
       #else
        return program.startAsProcess ("--page settings");
       #endif'''))
    edit('Source/MainComponent.cpp',
         ('    if (lang::isLinux)\n        return WindowPart::none;', f'    if ({UNIX})\n        return WindowPart::none;'),
         ('    if (! lang::isLinux)\n        fh::paint::windowButtons', f'    if (! ({UNIX}))\n        fh::paint::windowButtons'),
         ('withTrimmedRight (lang::isLinux ? 14', f'withTrimmedRight ({UNIX} ? 14'))
    edit('Source/SettingsComponent.cpp',
         ('getBoolValue ("closeToTray", ! lang::isLinux)', f'getBoolValue ("closeToTray", ! ({UNIX}))'),
         ('   #if JUCE_LINUX\n    StringArray linuxVst2Folders()\n    {\n', '''   #if JUCE_MAC
    StringArray linuxVst2Folders()
    {
        return { File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/VST").getFullPathName(),
                 "/Library/Audio/Plug-Ins/VST" };
    }
   #elif JUCE_LINUX
    StringArray linuxVst2Folders()
    {
'''),
         ('       #else\n        return "C:\\\\Program Files\\\\Common Files\\\\VST3";', '       #elif JUCE_MAC\n        return "/Library/Audio/Plug-Ins/VST3";\n       #else\n        return "C:\\\\Program Files\\\\Common Files\\\\VST3";'),
         ('       #if JUCE_LINUX\n        for (const auto& dir : linuxVst2Folders())', '       #if JUCE_LINUX || JUCE_MAC\n        for (const auto& dir : linuxVst2Folders())', 2),
         ('lang::isLinux ? "*.vst3;*.so"', 'lang::isMac ? "*.vst3;*.vst" : lang::isLinux ? "*.vst3;*.so"'),
         ('if (f.hasFileExtension (lang::isLinux ? "so" : "dll") && f.isDirectory())', 'if (! lang::isMac && f.hasFileExtension (lang::isLinux ? "so" : "dll") && f.isDirectory())'),
         ('       #else\n        windowsSoundButton.onClick = [] { File (', '''       #elif JUCE_MAC
        windowsSoundButton.onClick = []
        {
            ChildProcess p;   // Audio-MIDI-Setup: Geräte und Abtastraten
            p.start (StringArray { "/usr/bin/open", "-b", "com.apple.audio.AudioMIDISetup" });
            p.waitForProcessToFinish (5000);
        };
       #else
        windowsSoundButton.onClick = [] { File ('''),
         ('(lang::isLinux ? 0 : 12 + AM::switchH)', f'({UNIX} ? 0 : 12 + AM::switchH)'),
         ('#if ! JUCE_LINUX   // dort gibt es "exklusiv" nicht', '#if ! JUCE_LINUX && ! JUCE_MAC   // dort gibt es "exklusiv" nicht'),
         ('        if (lang::isLinux && mic == "Vocal Chain Cable")\n', '''        if (lang::isMac && AudioEngine::looksLikeVirtualCable (mic))
        {
            micInfo = L ("In Discord, OBS usw. als Mikrofon „{0}“ wählen.", "In Discord, OBS etc. choose “{0}” as the microphone.").replace ("{0}", mic);
        }
        else if (lang::isLinux && mic == "Vocal Chain Cable")
'''),
         ('lang::isLinux ? defaultVst3Folder() : String', f'{UNIX} ? defaultVst3Folder() : String'))
    edit('Source/UpdateChecker.cpp',
         ('(lang::isLinux ? "-Linux.zip" : ".exe")', '(lang::isMac ? "-Mac.zip" : lang::isLinux ? "-Linux.zip" : ".exe")'),
         ('    File getCurrentExe()  { return File::getSpecialLocation (File::currentExecutableFile); }\n',
          '    /** Was ausgetauscht wird: das Programm, auf dem Mac das ganze "Vocal Chain.app". */\n'
          '    File getCurrentExe()  { return File::getSpecialLocation (lang::isMac ? File::currentApplicationFile : File::currentExecutableFile); }\n'),
         ('exe.getSiblingFile (exe.getFileNameWithoutExtension() + (lang::isLinux ? ".old" : ".old.exe"))', f'exe.getSiblingFile (exe.getFileNameWithoutExtension() + ({UNIX} ? ".old" : ".old.exe"))'),
         ('(lang::isLinux ? ".new" : ".new.exe")', f'({UNIX} ? ".new" : ".new.exe")'),
         ('    target.deleteFile();\n\n    // 1. Anfrage', '    target.deleteRecursively();\n\n    // 1. Anfrage'),
         ('   #if JUCE_LINUX\n    // Die Release-Datei ist ein Zip', '''   #if JUCE_MAC
    // Die Release-Datei ist ein Zip mit "Vocal Chain.app": auspacken (ditto erhält Rechte und Signatur) und an die Stelle des Zips legen
    const auto unpackProgram = [&]
    {
        const auto folder = target.getSiblingFile (target.getFileName() + ".unpacked");
        folder.deleteRecursively();
        ChildProcess unzip;
        const bool ok = unzip.start (StringArray { "/usr/bin/ditto", "-x", "-k", target.getFullPathName(), folder.getFullPathName() }, 0)
                     && unzip.waitForProcessToFinish (120000) && unzip.getExitCode() == 0
                     && folder.getChildFile (String (JUCE_APPLICATION_NAME_STRING) + ".app").isDirectory()
                     && target.deleteFile() && folder.getChildFile (String (JUCE_APPLICATION_NAME_STRING) + ".app").moveFileTo (target);
        folder.deleteRecursively();
        return ok;
    };

    if ((r.assetSize > 0 && target.getSize() != r.assetSize) || header[0] != 'P' || header[1] != 'K' || ! unpackProgram())
   #elif JUCE_LINUX
    // Die Release-Datei ist ein Zip'''),
         ('    {\n        target.deleteFile();\n        setState (State::error, L ("Download unvollständig', '    {\n        target.deleteRecursively();\n        setState (State::error, L ("Download unvollständig'),
         ('    old.deleteFile();\n\n    // Eine laufende .exe', '    old.deleteRecursively();\n\n    // Eine laufende .exe'),
         ('   #if JUCE_LINUX\n    // Faderhaus liest die Version', '''   #if JUCE_MAC
    // Neue Version starten, sobald diese hier beendet ist (der Helfer überlebt das Ende der App)
    const auto quoted = "'" + exe.getFullPathName().replace ("'", "'\\\\''") + "'";
    const auto script = "i=0; while kill -0 " + String (Platform::getProcessId()) + " 2>/dev/null && [ $i -lt 150 ]; do sleep 0.2; i=$((i+1)); done; open " + quoted;
    ChildProcess helper;
    const bool started = helper.start (StringArray { "/bin/sh", "-c", "nohup /bin/sh -c \\"$0\\" >/dev/null 2>&1 &", script }, 0)
                      && helper.waitForProcessToFinish (5000);
    if (! started)
        setState (State::error, L ("Update installiert. Bitte die App einmal selbst neu starten.", "Update installed. Please restart the app yourself once."));
    else
    {
        Logger::writeToLog ("Update installiert, Neustart");
        JUCEApplicationBase::quit();
    }
   #elif JUCE_LINUX
    // Faderhaus liest die Version'''))

print(name, 'angepasst')
