#!/usr/bin/env python3
"""Schreibt die Produktliste mit den gerade veröffentlichten Versionen: products.py > products.tsv
Spalten: id, Name, Repo, Tag, Teile (JSON). Vocal Chain und Audio Splitter gibt es noch nicht für den Mac."""
import json, sys, urllib.request
base = 'https://raw.githubusercontent.com/Faderhaus-vst/faderhaus/main/'
load = lambda name: json.load(urllib.request.urlopen(base + name))
versions = load('versions.json').get('products')
versions = {v['id']: v for v in versions} if isinstance(versions, list) else versions
sys.stdout.reconfigure(encoding='utf8', newline='\n')
for p in load('catalog.json')['products']:
    parts = {k: p[k] for k in ('app', 'standalone', 'vst3') if k in p}
    if p['id'] in versions and p['id'] not in ('vocal-chain', 'audio-splitter'):
        print('\t'.join([p['id'], p['name'], p['repo'], 'v' + versions[p['id']]['version'].lstrip('v'), json.dumps(parts, ensure_ascii=False)]))
