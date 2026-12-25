#!/usr/bin/env python3
"""Signiert und packt ein gebautes Produkt wie im Release: package.py <products.tsv> <id> <Build-Ordner> <Ziel>
VST3:       <Name>-Mac.vst3.zip mit <Bundle>.vst3/, dazu die Audio Unit als <Name>-Mac.component.zip mit <Bundle>.component/
    Programme: <Name>-Standalone-Mac.zip bzw. <Name>-Mac.zip mit <Name>.app/
Namen nach derselben Regel wie Platform::assetName in der App. Prüft Version, beide Architekturen und Signatur."""
import json, os, plistlib, shutil, subprocess, sys, tempfile

listing, pid, build, target = sys.argv[1:5]
row = next(l.rstrip('\n').split('\t') for l in open(listing, encoding='utf8') if l.startswith(pid + '\t'))
version, parts = row[3].lstrip('v'), json.loads(row[4])
sign_id = os.environ.get('SIGN_ID') or '-'

def asset(name):
    for ending in ('.vst3.zip', '.zip', '.exe'):
        if name.lower().endswith(ending):
            return name[:-len(ending)] + '-Mac' + ('.zip' if ending == '.exe' else ending)

def find(bundle):
    for folder, dirs, _ in os.walk(build):
        if '_artefacts' in folder and bundle in dirs:
            return os.path.join(folder, bundle)
        dirs[:] = [d for d in dirs if not d.endswith(('.vst3', '.app', '.component'))]

def sign(path):
    command = ['codesign', '--force', '--sign', sign_id]
    if sign_id != '-':
        command += ['--timestamp', '--options', 'runtime']
        if path.endswith('.app'):   # Mikrofon; fremde Plugins laden (FH Split, FH Mixer als Programm, Vocal Chain)
            command += ['--entitlements', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'app.entitlements')]
    subprocess.run(command + [path], check=True)
    subprocess.run(['codesign', '--verify', '--strict', '--verbose=2', path], check=True)

os.makedirs(os.path.join(target, pid), exist_ok=True)
problems = []
jobs = [(kind, part['bundle'] if kind == 'vst3' else part['exe'][:-4] + '.app', asset(part['asset'])) for kind, part in parts.items()]
jobs += [('au', bundle[:-5] + '.component', name[:-9] + '.component.zip') for kind, bundle, name in jobs if kind == 'vst3']
AU_CODES = {'MtEq': 'Mteq', 'Rv3D': 'Rv3d'}   # GarageBand verlangt: erster Buchstabe groß, der Rest klein. Nie ändern
# Effekte mit MIDI-Eingang gibt es doppelt: als normalen Effekt (aufx, Logic gibt ihm kein MIDI) und als "X (MIDI)" (aumf, in Logic
# im Instrument-Slot unter "AU MIDI-controlled Effects", Ton über Side Chain). Derselbe Code, nur zwei Einträge.
MIDI_EFFECTS = {'pb-bass-control-2', 'pb-geode', 'pb-harmonizer', 'pb-hue', 'pb-kick-duck', 'pb-talk-box', 'pb-tune', 'pb-visuals', 'pb-vocoder'}
for kind, bundle, zip_name in jobs:
    source = find(bundle)
    if source is None:
        problems.append(f'{bundle} fehlt'); continue
    with tempfile.TemporaryDirectory() as tmp:
        copy = os.path.join(tmp, bundle)
        shutil.copytree(source, copy, symlinks=True)
        info = plistlib.load(open(os.path.join(copy, 'Contents/Info.plist'), 'rb'))
        binary = os.path.join(copy, 'Contents/MacOS', info['CFBundleExecutable'])
        if info['CFBundleExecutable'] != os.path.splitext(bundle)[0]:
            problems.append(f'{bundle}: Programmdatei heisst {info["CFBundleExecutable"]}')
        if info.get('CFBundleShortVersionString') != version:
            problems.append(f'{bundle}: Version {info.get("CFBundleShortVersionString")} statt {version}')
        archs = subprocess.run(['lipo', '-archs', binary], check=True, capture_output=True, text=True).stdout.split()
        if sorted(archs) != ['arm64', 'x86_64']:
            problems.append(f'{bundle}: nur {archs}')
        if kind == 'vst3':   # siehe build-products.sh: mehr als die drei Einstiege darf ein Plugin nicht zeigen
            names = {l.split()[-1] for l in subprocess.run(['nm', '-gU', binary], check=True, capture_output=True, text=True).stdout.splitlines() if len(l.split()) == 3}
            if names != {'_GetPluginFactory', '_bundleEntry', '_bundleExit'}:
                problems.append(f'{bundle}: {len(names)} sichtbare Namen, z. B. {sorted(names)[:4]}')
        if kind == 'au':
            component = info['AudioComponents'][0]
            component['subtype'] = AU_CODES.get(component['subtype'], component['subtype'])
            if component['type'] == 'aumf' and pid not in MIDI_EFFECTS:
                problems.append(f'{bundle}: MIDI-Effekt fehlt in MIDI_EFFECTS')
            if pid in MIDI_EFFECTS:
                component['type'] = 'aufx'
                info['AudioComponents'] = [component, dict(component, type='aumf', name=component['name'] + ' (MIDI)')]
            for code in (component['subtype'], component['manufacturer']):
                if len(code) != 4 or not code[0].isupper() or code[1:] != code[1:].lower():
                    problems.append(f'{bundle}: Kennung {code} geht in GarageBand nicht')
            plistlib.dump(info, open(os.path.join(copy, 'Contents/Info.plist'), 'wb'))
            names = {l.split()[-1] for l in subprocess.run(['nm', '-gU', binary], check=True, capture_output=True, text=True).stdout.splitlines() if len(l.split()) == 3}
            if '_' + component['factoryFunction'] not in names or any(not n.endswith('AUFactory') for n in names):
                problems.append(f'{bundle}: sichtbare Namen {sorted(names)[:4]}')
            print(component['type'], component['subtype'], component['manufacturer'], component['name'])
        subprocess.run(['strip', '-x', binary], check=True)
        sign(copy)
        zipped = os.path.join(target, pid, zip_name)
        if os.path.exists(zipped):
            os.remove(zipped)
        subprocess.run(['ditto', '-c', '-k', '--norsrc', '--keepParent', copy, zipped], check=True)
        print(os.path.basename(zipped), os.path.getsize(zipped) // 1024, 'KB', archs)
if problems:
    print('; '.join(problems))
sys.exit(1 if problems else 0)
