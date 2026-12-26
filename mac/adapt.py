#!/usr/bin/env python3
"""Passt den Quellcode eines Produkts bzw. JUCE für macOS an: adapt.py <Ordner> [--juce]
Läuft NACH linux/patches/<id>.patch: die Linux-Anpassungen (Clang-/GCC-Korrekturen, gemeinsamer Speicher) gelten auf dem
Mac fast alle auch. Hier stehen nur die Unterschiede. Mehrfach aufrufen schadet nicht."""
import os, re, subprocess, sys

root = sys.argv[1]
changed = []

def edit(path, change):
    with open(path, encoding='utf8', newline='') as f:
        old = f.read()
    new = change(old.replace('\r\n', '\n'))
    if new != old.replace('\r\n', '\n'):
        with open(path, 'w', encoding='utf8', newline='') as f:
            f.write(new)
        changed.append(os.path.relpath(path, root))

if '--juce' in sys.argv:
    # Einstellungen und Presets nach ~/Library/Application Support statt direkt nach ~/Library
    path = os.path.join(root, 'modules/juce_core/native/juce_Files_mac.mm')
    edit(path, lambda s: re.sub(r'(case userApplicationDataDirectory:\s*resultPath = )"~/Library";', r'\1"~/Library/Application Support";', s))
    if '"~/Library/Application Support"; break;' not in open(path, encoding='utf8').read():
        sys.exit('JUCE: Stelle fuer Application Support nicht gefunden')
    print('JUCE', changed or 'unveraendert')
    sys.exit()

RUN_LOOP = '''// Nur diese zwei Namen aus CoreFoundation: der ganze Header braechte einen zweiten Typ "Point" mit
extern "C" const struct __CFString* const kCFRunLoopDefaultMode;
extern "C" int CFRunLoopRunInMode (const struct __CFString*, double, unsigned char);'''

UNIX = '(defined (__linux__) || defined (__APPLE__))'

def shared_memory(s):
    """Gemeinsamer Speicher zwischen Plugins: gleicher Weg wie Linux, zwei Eigenheiten von macOS:
    shm_open kennt O_CLOEXEC nicht, und ftruncate geht nur einmal (beim Anlegen)."""
    if 'shm_open' not in s:
        return s
    if '__APPLE__' not in s:
        s = s.replace('defined (__linux__)', UNIX)
        s = s.replace(' #include <sys/mman.h>\n', ' #include <sys/mman.h>\n #include <sys/stat.h>\n')
    s = s.replace('O_RDWR | O_CREAT | O_CLOEXEC', 'O_RDWR | O_CREAT')
    # Namen sind auf dem Mac höchstens 31 Zeichen lang: längere (nur in Tests) durch eine Prüfsumme ersetzen
    s = s.replace('shm_open (("/" + key + "-" + std::to_string (getuid())).c_str()',
                  'shm_open ((key.size() > 23 ? "/fh" + std::to_string (std::hash<std::string>() (key)) : "/" + key + "-" + std::to_string (getuid())).c_str()')
    return re.sub(r'if \((::)?ftruncate \(fd, \(off_t\) ([^;\n]+?)\) == 0\)\n',
                  lambda m: 'struct stat info {};\n            if ((::fstat (fd, &info) == 0 && info.st_size > 0) || ::ftruncate (fd, (off_t) %s) == 0)\n' % m.group(2), s)

def plugin_folders(s):
    """FH Split und FH Mixer: wo fremde Plugins liegen und wo Faderhaus seine Liste ablegt."""
    s = s.replace('''   #if JUCE_LINUX
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Faderhaus")''', '''   #if JUCE_LINUX || JUCE_MAC
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Faderhaus")''')
    s = s.replace('JUCE_LINUX ? "so" : "dll"', 'JUCE_MAC ? "vst" : JUCE_LINUX ? "so" : "dll"')
    if 'Audio/Plug-Ins/VST3' not in s:
        s = s.replace('''File ("/usr/local/lib/vst3") };
   #else''', '''File ("/usr/local/lib/vst3") };
   #elif JUCE_MAC
    const Array<File> roots { File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/VST3"), File ("/Library/Audio/Plug-Ins/VST3") };
   #else''')
    return s

def sync_check(s):
    """Reverb 4D, Prüfprogramm: Ereignisschleife."""
    if '__APPLE__' in s:
        return s
    s = s.replace('#elif defined (__linux__)\n #include <juce_events', '#elif defined (__APPLE__)\n' + RUN_LOOP + '\n#elif defined (__linux__)\n #include <juce_events')
    return s.replace('           #else\n            while (juce::detail::dispatch', '           #elif defined (__APPLE__)\n            CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.002, false);\n           #else\n            while (juce::detail::dispatch')

FILES = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'files')

def place(name, target, before=''):
    with open(os.path.join(FILES, name), encoding='utf8') as f:
        text = before + f.read()
    with open(os.path.join(root, target), 'w', encoding='utf8', newline='\n') as f:
        f.write(text)
    changed.append(target)

def replace(path, *pairs):
    """Ersetzt genau; fehlt eine Stelle, bricht der Bau ab statt still etwas Falsches zu bauen."""
    def change(s):
        for a, b in pairs:
            if b in s:
                continue
            if a not in s:
                sys.exit(f'{path}: Stelle nicht gefunden: {a[:80]}')
            s = s.replace(a, b)
        return s
    edit(os.path.join(root, path), change)

ARC = 'set_source_files_properties(%s PROPERTIES COMPILE_OPTIONS "-fobjc-arc")\n'
FRAMEWORKS = '"-framework OpenGL" "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo" "-framework VideoToolbox"'
has = lambda path: os.path.exists(os.path.join(root, path))

if has('Engine/FhVisEngine.cmake'):   # FH Visuals
    place('EglContext.h', 'Engine/EglContext.h')
    place('VideoReaderMac.mm', 'Engine/VideoReaderMac.mm')
    place('Mp4WriterMac.mm', 'Io/Mp4WriterMac.mm')
    place('LoopbackCaptureMac.cpp', 'Io/LoopbackCaptureMac.cpp')
    replace('Engine/FhVisEngine.cmake',
            ('"/VideoReaderLinux.cpp")', '"/VideoReaderMac.mm")\n    ' + ARC.strip() % '${FHVIS_ENGINE_DIR}/VideoReaderMac.mm'),
            ('target_link_libraries(${target} PRIVATE EGL)', 'target_link_libraries(${target} PRIVATE %s)' % FRAMEWORKS))
    # nie mitten im Zeichnen abschießen: ohne Grafikkarte dauert ein Bild lange, und Aufräumen ohne GL-Kontext stürzt auf dem Mac ab
    # der Katalog lädt im Hintergrund weiter, wenn das Fenster zugeht: er muss die Szenen-Verwaltung am Leben halten
    if 'runInBackground' not in open(os.path.join(root, 'Engine/Library/SceneStore.h'), encoding='utf8').read():   # ab 0.1.2 im Plugin selbst gelöst
        replace('Source/VisualsProcessor.h', ('std::unique_ptr<SceneStore> sceneStore;', 'std::shared_ptr<SceneStore> sceneStore;'),
                ('        SceneStore& store();\n', '        SceneStore& store();\n        std::shared_ptr<SceneStore> sharedStore()   { store(); return sceneStore; }\n'))
        replace('Source/SceneBrowser.cpp', ('auto* st = &proc.store();', 'auto st = proc.sharedStore();'))
    replace('Source/VisualHost.cpp', ('stopThread (4000);', 'stopThread (30000);'))
    replace('CMakeLists.txt', ('Io/Mp4WriterLinux.cpp)', 'Io/Mp4WriterMac.mm)\n    ' + ARC.strip() % 'Io/Mp4WriterMac.mm'),
            ('Io/LoopbackCaptureLinux.cpp', 'Io/LoopbackCaptureMac.cpp'))
if has('Source/VisualsBridge.cpp'):   # FH Viewer: GLSL 1.20, also ein Kontext mit OpenGL 2.1
    place('EglContext.h', 'Source/EglContext.h', '#define FH_GL_LEGACY 1\n')
    place('Mp4WriterMac.mm', 'Source/Mp4WriterMac.mm')
    replace('CMakeLists.txt', ('"Source/Mp4WriterLinux.cpp")', '"Source/Mp4WriterMac.mm")\n    ' + ARC.strip() % 'Source/Mp4WriterMac.mm'),
            ('target_link_libraries(PbViewer PRIVATE EGL)', 'target_link_libraries(PbViewer PRIVATE %s)' % FRAMEWORKS))
    def bridge(s):
        if 'CGLGetCurrentContext' in s:
            return s
        s = s.replace(' #include <EGL/egl.h>', ' #define GL_SILENCE_DEPRECATION 1\n #include <juce_opengl/juce_opengl.h>   // vor Apples OpenGL-Dateien\n #include <OpenGL/OpenGL.h>')
        return re.sub(r'(       #else\n)        EGLDisplay display.*?\n        }\n(       #endif)',
                      r'\1        CGLContextObj context = CGLGetCurrentContext();\n        ~RestoreContext()   { CGLSetCurrentContext (context); }\n\2', s, flags=re.S)
    edit(os.path.join(root, 'Source/VisualsBridge.cpp'), bridge)
if has('Source/App/VirtualMidiPort.cpp'):   # Critter Band
    replace('Source/App/Main.cpp', ('#if JUCE_LINUX\n        setUsingNativeTitleBar (true);', '#if JUCE_LINUX || JUCE_MAC\n        setUsingNativeTitleBar (true);'))
    replace('Source/PluginEditor.h', ('#if JUCE_LINUX\n    static constexpr int titleHeight', '#if JUCE_LINUX || JUCE_MAC\n    static constexpr int titleHeight'))
    replace('Tests/HostTest.cpp', ('#else\nnamespace juce::detail { bool dispatch', '#elif defined (__APPLE__)\n' + RUN_LOOP + '\n#else\nnamespace juce::detail { bool dispatch'),
            ('       #else\n        while (juce::detail::dispatch', '       #elif defined (__APPLE__)\n        CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.002, false);\n       #else\n        while (juce::detail::dispatch'))
if has('CMakeLists.txt') and (has('Engine/FhVisEngine.cmake') or has('Source/VisualsBridge.cpp')):
    edit(os.path.join(root, 'CMakeLists.txt'), lambda s: s if 'enable_language(OBJCXX)' in s else re.sub(r'(?m)^(project\s*\([^)]*\))', r'\1\nenable_language(OBJCXX)', s, count=1))

for folder, dirs, files in os.walk(root):
    dirs[:] = [d for d in dirs if d not in ('.git', 'libs', 'build', '_deps')]
    for name in files:
        path = os.path.join(folder, name)
        if name.endswith(('.h', '.cpp')):
            with open(path, encoding='utf8', errors='replace') as f:
                text = f.read()
            # Tasten: was unter Windows Strg ist, ist auf dem Mac Cmd (Strg und Klick öffnet dort das Kontextmenü)
            if re.search(r'isCtrlDown|ctrlModifier|\b(Ctrl|Strg)\b', text):
                edit(path, lambda s: re.sub(r'\b(Ctrl|Strg)\b', 'Cmd', s.replace('isCtrlDown', 'isCommandDown').replace('ctrlModifier', 'commandModifier')))
            if name == 'FhPro.cpp' and 'pro::ink (' not in text:   # neue Produkte ohne Linux-Patch
                edit(path, lambda s: re.sub(r'(\bt\.\w+ = )ink \(', r'\1pro::ink (', s))
            if 'juce::jmax<size_t>' in text:   # auf dem Mac verwechselt der Compiler das mit einer SIMD-Fassung
                edit(path, lambda s: s.replace('juce::jmax<size_t>', 'std::max<size_t>'))
            if 'shm_open' in text:
                edit(path, shared_memory)
            if name == 'PluginCatalog.cpp':
                edit(path, plugin_folders)
            if name == 'SyncCheck.cpp':
                edit(path, sync_check)
            if name == 'PluginBrowser.cpp':
                edit(path, lambda s: s.replace('JUCE_LINUX ? "*.vst3;*.so"', 'JUCE_MAC ? "*.vst3;*.vst" : JUCE_LINUX ? "*.vst3;*.so"'))

# Audio Units für Logic und GarageBand zusätzlich zum VST3 (Vorlagen: PbKit.cmake und die Produkte mit eigenem juce_add_plugin)
for path in ('kit/PbKit.cmake', 'CMakeLists.txt'):
    if has(path) and 'juce_add_plugin' in open(os.path.join(root, path), encoding='utf8').read():
        edit(os.path.join(root, path), lambda s: re.sub(r'(FORMATS\s+|pb_formats )VST3(?!\s+AU\b)', r'\1VST3 AU', s))

if has('Tools/PluginScan.cpp'):   # FH Ensemble Player: das Suchprogramm gehört auch in die Audio Unit
    edit(os.path.join(root, 'CMakeLists.txt'), lambda s: s if 'PbEnsemblePlayer_AU' in s else s + """
add_dependencies(PbEnsemblePlayer_AU FhPluginScan)
add_custom_command(TARGET PbEnsemblePlayer_AU POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:PbEnsemblePlayer_AU>/Resources"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:FhPluginScan>" "$<TARGET_BUNDLE_CONTENT_DIR:PbEnsemblePlayer_AU>/Resources/FhPluginScan"
    VERBATIM)
""")

if has('Source/Packs.cpp') and has('Tests/OszilloTest.cpp'):   # FH Oszillo: echtes Preset-Pack prüfen (läuft im Test-Job)
    place('OszilloPackCheck.cpp', 'Tests/PackCheck.cpp')
    edit(os.path.join(root, 'CMakeLists.txt'), lambda s: s if 'PbOszilloPackCheck' in s else s + """
add_executable(PbOszilloPackCheck Tests/PackCheck.cpp)
target_link_libraries(PbOszilloPackCheck PRIVATE PbOszillo)
target_compile_definitions(PbOszilloPackCheck PRIVATE $<TARGET_PROPERTY:PbOszillo,COMPILE_DEFINITIONS>)
target_include_directories(PbOszilloPackCheck PRIVATE $<TARGET_PROPERTY:PbOszillo,INCLUDE_DIRECTORIES>)
target_compile_features(PbOszilloPackCheck PRIVATE cxx_std_17)
""")

if has('Source/PulseAudioDevices.h'):   # Vocal Chain, Audio Splitter
    subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'apps.py'), root], check=True)

print(os.path.basename(os.path.abspath(root)), changed or 'nichts anzupassen')
