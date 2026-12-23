#!/usr/bin/env python3
"""Passt den Quellcode eines Produkts bzw. JUCE für macOS an: adapt.py <Ordner> [--juce]
Läuft NACH linux/patches/<id>.patch: die Linux-Anpassungen (Clang-/GCC-Korrekturen, gemeinsamer Speicher) gelten auf dem
Mac fast alle auch. Hier stehen nur die Unterschiede. Mehrfach aufrufen schadet nicht."""
import os, re, sys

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
    s = s.replace('#elif defined (__linux__)\n #include <juce_events', '#elif defined (__APPLE__)\n #include <CoreFoundation/CoreFoundation.h>\n#elif defined (__linux__)\n #include <juce_events')
    return s.replace('           #else\n            while (juce::detail::dispatch', '           #elif defined (__APPLE__)\n            CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.002, false);\n           #else\n            while (juce::detail::dispatch')

for folder, dirs, files in os.walk(root):
    dirs[:] = [d for d in dirs if d not in ('.git', 'libs', 'build', '_deps')]
    for name in files:
        path = os.path.join(folder, name)
        if name.endswith(('.h', '.cpp')):
            with open(path, encoding='utf8', errors='replace') as f:
                text = f.read()
            if 'shm_open' in text:
                edit(path, shared_memory)
            if name == 'PluginCatalog.cpp':
                edit(path, plugin_folders)
            if name == 'SyncCheck.cpp':
                edit(path, sync_check)
            if name == 'PluginBrowser.cpp':
                edit(path, lambda s: s.replace('JUCE_LINUX ? "*.vst3;*.so"', 'JUCE_MAC ? "*.vst3;*.vst" : JUCE_LINUX ? "*.vst3;*.so"'))

print(os.path.basename(os.path.abspath(root)), changed or 'nichts anzupassen')
