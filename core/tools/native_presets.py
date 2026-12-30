#!/usr/bin/env python3
"""Lossless, board-specific copies of cards formatted by genuine firmware.

This module never constructs a filesystem or modifies any captured sector.
Missing native captures fail explicitly; there is no generic fallback.
"""
import gzip
import hashlib
import json
import os
from pathlib import Path

SIZES = (8, 16, 32, 64, 128)
BOARDS = ('nem4', 'rh29')
PRESETS = Path(__file__).resolve().parent.parent / 'mmc-presets'

def catalog(root=PRESETS):
    p = root / 'manifest.json'
    return json.loads(p.read_text()) if p.is_file() else {}

def clone(mib, target, board='nem4', root=PRESETS):
    if board == 'rh47': board = 'rh29' # the same slot and formatter; captured on RH-29
    if mib not in SIZES or board not in BOARDS:
        raise ValueError('choose nem4 or rh29 and 8, 16, 32, 64 or 128 MiB')
    item = catalog(root).get(f'{board}-{mib}')
    if item is None:
        raise ValueError(f'{board} {mib} MiB has no verified native format capture; '
                         'use raw and format in the stock Memory card application, '
                         'or select an available native preset')
    target = Path(target)
    if os.path.lexists(str(target)+'.iterum-cid'):
        raise FileExistsError('a persistent card identity already exists for this path; choose a fresh image name')
    # The path is determined by the board and capacity, not an untrusted manifest.
    template = root / f'{board}-{mib}.img.gz'
    expected = mib * 1048576
    if item['bytes'] != expected:
        raise ValueError('native preset capacity mismatch')
    # Open the template before creating the destination. Do not touch existing cards.
    with gzip.open(template, 'rb') as src:
        dst = target.open('xb')
        try:
            with dst:
                h = hashlib.sha256()
                n = 0
                for blob in iter(lambda: src.read(1048576), b''):
                    n += len(blob)
                    if n > expected:
                        raise ValueError('native preset is larger than the selected capacity')
                    dst.write(blob)
                    h.update(blob)
                if n != expected or h.hexdigest() != item['sha256']:
                    raise ValueError('native preset length or SHA-256 mismatch')
        except BaseException:
            target.unlink(missing_ok=True)
            raise
    print(f'{target}: {mib} MiB, {board} native Nokia-format capture, exact SHA-256 verified')
