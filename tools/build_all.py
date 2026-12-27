#!/usr/bin/env python3
"""Generates assets and maps, compiles the game modules and packs hardline.pk3 into dist/."""
import os, shutil, subprocess, sys, zipfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import assets, maps

data = os.path.join(ROOT, 'out', 'data')
shutil.rmtree(data, ignore_errors=True)
assets.build(data, os.path.join(ROOT, 'src', 'cgame', 'cg_modeldata.h'))
maps.build(data)
subprocess.check_call([os.path.join(ROOT, 'build.sh')])
shutil.copytree(os.path.join(ROOT, 'out', 'vm'), os.path.join(data, 'vm'))
shutil.copy(os.path.join(ROOT, 'config', 'default.cfg'), data)
dist = os.path.join(ROOT, 'dist', 'hardline')
os.makedirs(dist, exist_ok=True)
with zipfile.ZipFile(os.path.join(dist, 'hardline.pk3'), 'w', zipfile.ZIP_DEFLATED) as z:
    for base, _, files in os.walk(data):
        for f in sorted(files):
            full = os.path.join(base, f)
            z.write(full, os.path.relpath(full, data))
print('wrote', os.path.join(dist, 'hardline.pk3'))
