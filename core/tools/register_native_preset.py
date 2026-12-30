#!/usr/bin/env python3
"""Register a reviewed, genuine firmware-formatted, empty personal-data-free card.

Use only after confirming the Memory card screen displays the selected capacity
and the native format has completed. The operator supplies the firmware source,
and explicitly attests that the source image was produced by the guest (or a
physical phone), not a host formatter. The payload is copied unmodified.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
from inspect_card import inspect
from native_presets import BOARDS, SIZES, PRESETS, catalog

def sha(path):
    h=hashlib.sha256()
    with open(path,'rb') as f:
        for b in iter(lambda:f.read(1048576),b''):h.update(b)
    return h.hexdigest()

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('board',choices=BOARDS)
    p.add_argument('mib',type=int,choices=SIZES)
    p.add_argument('image',type=Path)
    p.add_argument('--firmware',required=True)
    p.add_argument('--mcu',type=Path,required=True)
    p.add_argument('--ppm',type=Path,required=True)
    p.add_argument('--origin',required=True,choices=('emulated-stock-firmware','physical-phone'))
    p.add_argument('--confirmed',action='store_true',required=True)
    a=p.parse_args()
    r=inspect(a.image)
    if r['image_bytes'] != a.mib*1048576 or not r['fat_copies_identical']:
        p.error('invalid capacity or mismatched FAT copies')
    if any(e['type']=='file' for e in r['entries']):
        p.error('preset must not contain personal or game files')
    if not r['entries'] or r['geometry']['boot_label']!='Memory card' or not r['geometry']['oem'].startswith('EPOC'):
        p.error('qualify the native Memory card format and allow its directory initialization to complete')
    key=f'{a.board}-{a.mib}'
    PRESETS.mkdir(exist_ok=True)
    manifest=catalog()
    if key in manifest:
        p.error('preset already registered; preserve previous capture')
    dest=PRESETS/(key+'.img.gz')
    if dest.exists():
        p.error('capture already exists')
    payload_sha=sha(a.image)
    m=dict(bytes=r['image_bytes'],sha256=payload_sha,firmware=a.firmware,
           mcu_sha256=sha(a.mcu),ppm_sha256=sha(a.ppm),origin=a.origin,
           geometry=r['geometry'],entries=r['entries'])
    with open(dest,'xb') as f:
        with gzip.GzipFile(filename='',fileobj=f,mode='wb',mtime=0,compresslevel=6) as g:
            with a.image.open('rb') as src:
                for b in iter(lambda:src.read(1048576),b''):g.write(b)
    # Validate and record the full capture, not a regenerated header/metadata.
    manifest[key]=m
    manifest_path=PRESETS/'manifest.json'
    pending=PRESETS/'manifest.json.tmp'
    pending.write_text(json.dumps(manifest,indent=2,sort_keys=True)+'\n')
    pending.replace(manifest_path)
    print(key, payload_sha, dest)
if __name__=='__main__':main()
