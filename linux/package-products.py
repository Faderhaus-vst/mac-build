#!/usr/bin/env python3
"""Packt gebaute Produkte wie im Release: package-products.py <products.tsv> <out> <Ziel>
VST3:       <Name>-Linux.vst3.zip mit <Bundle>.vst3/ (nur x86_64-linux und Resources)
Standalone: <Name>-Standalone-Linux.zip mit <Name>/<Programm>
App:        <Name>-Linux.zip mit <Programm>
Namen nach derselben Regel wie Platform::assetName in der App."""
import json, os, re, subprocess, sys, zipfile

listing, out, target = sys.argv[1:4]
os.makedirs(target, exist_ok=True)

def asset(name):
    for ending in ('.vst3.zip', '.zip', '.exe'):
        if name.lower().endswith(ending):
            return name[:-len(ending)] + '-Linux' + ('.zip' if ending == '.exe' else ending)

def put(z, path, name, executable):
    info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
    info.external_attr = (0o100755 if executable else 0o100644) << 16
    info.compress_type = zipfile.ZIP_DEFLATED
    with open(path, 'rb') as f:
        z.writestr(info, f.read(), compresslevel=9)

problems = 0
for line in open(listing, encoding='utf8'):
    pid, name, repo, tag, parts = line.rstrip('\n').split('\t')
    parts, src = json.loads(parts), os.path.join(out, pid)
    for kind in ('vst3', 'standalone', 'app'):
        if kind not in parts or not os.path.isdir(src):
            continue
        dest = os.path.join(target, pid)
        os.makedirs(dest, exist_ok=True)
        file = os.path.join(dest, asset(parts[kind]['asset']))
        if kind == 'vst3':
            bundle = parts[kind]['bundle']
            binary = os.path.join(src, bundle, 'Contents', 'x86_64-linux', bundle[:-5] + '.so')
            info = os.path.join(src, bundle, 'Contents', 'Resources', 'moduleinfo.json')
            if not os.path.isfile(binary) or not os.path.isfile(info):
                print('FEHLT', pid, bundle, os.listdir(src)); problems += 1; continue
            version = re.search(r'"Version"\s*:\s*"([^"]+)"', open(info, encoding='utf8').read()).group(1)
            if version != tag.lstrip('v'):
                print('VERSION', pid, version, 'statt', tag); problems += 1
            subprocess.run(['strip', '--strip-unneeded', binary], check=True)
            with zipfile.ZipFile(file, 'w') as z:
                base = os.path.join(src, bundle)
                for d, _, files in sorted(os.walk(base)):
                    for f in sorted(files):
                        p = os.path.join(d, f)
                        put(z, p, os.path.join(bundle, os.path.relpath(p, base)), f.endswith('.so'))
        else:
            exe = parts[kind]['exe'][:-4]
            program = os.path.join(src, exe)
            if not os.path.isfile(program):
                print('FEHLT', pid, exe, os.listdir(src)); problems += 1; continue
            subprocess.run(['strip', program], check=True)
            with zipfile.ZipFile(file, 'w') as z:
                put(z, program, exe if kind == 'app' else exe + '/' + exe, True)
print('fertig,', problems, 'Probleme')
sys.exit(1 if problems else 0)
