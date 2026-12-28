#!/usr/bin/env python3
"""Regenerates data/hardline-data.pk3 (textures, models, sounds, maps).

Only needed after editing tools/assets.py or tools/maps.py. A normal build uses
the committed pk3. Needs numpy and Pillow.
"""
import os, shutil, sys, zipfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import assets, maps

data = os.path.join(ROOT, 'out', 'data')
shutil.rmtree(data, ignore_errors=True)
assets.build(data, os.path.join(ROOT, 'src', 'cgame', 'cg_modeldata.h'))
maps.build(data)
out = os.path.join(ROOT, 'data', 'hardline-data.pk3')
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for base, dirs, files in os.walk(data):
        dirs.sort()
        for f in sorted(files):
            full = os.path.join(base, f)
            z.write(full, os.path.relpath(full, data))
print('wrote', out)
