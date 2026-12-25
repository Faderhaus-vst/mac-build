#!/usr/bin/env python3
"""Lädt alle veröffentlichten Mac-Dateien laut versions.json: fetch-published.py <Ziel>/<id>/<Datei>; prüft Größe und SHA-256."""
import hashlib, json, os, sys, urllib.request
from concurrent.futures import ThreadPoolExecutor
target = sys.argv[1]
url = 'https://raw.githubusercontent.com/Faderhaus-vst/faderhaus/main/versions.json'
products = json.loads(urllib.request.urlopen(url).read().decode('utf-8-sig'))['products']
jobs = [(p['id'], a) for p in products if p['id'] != 'faderhaus' for a in p['assets'] if '-Mac.' in a['name']]
def fetch(job):
    pid, a = job
    try:
        data = urllib.request.urlopen(a['url'], timeout=120).read()
        digest = 'sha256:' + hashlib.sha256(data).hexdigest()
        want = a.get('digest') or a.get('sha256') or ''
        if (a.get('size') and len(data) != a['size']) or (want and want.split(':')[-1] != digest[7:]): return f'{pid} {a["name"]}: Inhalt falsch'
        os.makedirs(os.path.join(target, pid), exist_ok=True)
        open(os.path.join(target, pid, a['name']), 'wb').write(data)
    except Exception as e: return f'{pid} {a["name"]}: {e}'
with ThreadPoolExecutor(8) as pool: bad = [r for r in pool.map(fetch, jobs) if r]
print(len(jobs), 'Dateien,', len(bad), 'Fehler', *bad, sep='\n')
sys.exit(1 if bad or not jobs else 0)
