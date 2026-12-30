#!/usr/bin/env python3
"""Reproduce the native Nokia-format run with the qualified NEM-4/RH-29
firmware pair, on a NEW disposable virtual card in a new output folder.
The saved screenshots let an operator verify the actual guest dialog.
This menu script is calibrated for the named stock firmware revisions and
a fresh English setup; other firmware/theme/menu layouts may require manual
live control instead.
"""
import argparse
import json
import os
import pathlib
import subprocess
from make_card import raw, blank
from inspect_card import inspect
from mmc_trace_summary import summarize

BASE=pathlib.Path(__file__).resolve().parent.parent
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('board',choices=('nem4','rh29'))
    p.add_argument('mcu',type=pathlib.Path)
    p.add_argument('ppm',type=pathlib.Path)
    p.add_argument('output',type=pathlib.Path)
    p.add_argument('--mib', type=int, choices=(8,16,32,64,128), default=32)
    p.add_argument('--format-ticks', type=int, help='override board ticks allowed for the native format before checking its naming dialog')
    p.add_argument('--verify-preset', action='store_true', help='boot an exact native preset and inspect the card without reformatting')
    a=p.parse_args()
    out=a.output.resolve()
    if any(c.isspace() for c in str(out)):p.error("output path cannot contain whitespace (live screenshot command)")
    out.mkdir(parents=True,exist_ok=False)
    card=out/'card.img'
    if a.verify_preset:blank(a.mib, card, a.board)
    else:raw(a.mib,card)
    env={k:v for k,v in os.environ.items() if not k.startswith('ITERUM_')}
    env.update(ITERUM_CONTROL='1',ITERUM_CARD=str(card),ITERUM_CARD_MODE='rw',
               ITERUM_TRACE_MMC='1',ITERUM_FLASH_STATE=str(out/'phone.iflash'))
    exe=BASE/'build'/'iterum'
    if not exe.exists():exe=BASE/'bin'/'iterum-linux-x86_64'
    cmd=[str(exe),a.board,str(a.mcu.resolve()),str(a.ppm.resolve()),str(out/'rom.dec'),
         '900000000000','bringup',str(out/'final.ppm'),'lcd','3','60','40']
    def shot(name):return f'shot {out/name}'
    # Fresh English setup and the exact observed menu movements. The guest
    # formats only the new disposable card; the host never creates a FAT.
    seq=['run 13000000000',shot('initial.ppm')]
    for k in ('lsk','lsk','lsk','rsk'):seq += [f'key {k}','run 1000000000']
    seq += ['key end','run 100000000','key menu','run 600000000',shot('menu.ppm')]
    movements=('down','down','select','down','down','right','select') if a.board=='nem4' else ('down','select','down','right','select')
    for k in movements:seq += [f'key {k}','run 250000000' if k=='select' else 'run 60000000']
    # 128 MiB takes more than 80B ticks on NEM-4 and more than 46B on
    # RH-29. Running the earlier 128B budget enabled the guest screensaver
    # over its completed name dialog. Shorter board-specific windows
    # are based on the actual sequential-write trace; review screenshots
    # before registration, since other firmware/menu timing may vary.
    budget = (90000000000 if a.board=='nem4' else 60000000000) if a.mib==128 else max(15000000000,a.mib*1000000000)
    if a.format_ticks is not None:
        if a.format_ticks<=0:p.error('format ticks must be positive')
        budget=a.format_ticks
    if a.verify_preset:
        # Only inspect the original Memory card application, never select Format.
        seq += ['run 500000000',shot('card-info.ppm')]
    else:
        seq += ['run 300000000',shot('format-prompt.ppm'),'key lsk','run 600000000',
                shot('format-in-progress.ppm'), f'run {budget}',
                shot('format-finished.ppm'),'key lsk','run 500000000',shot('card-info.ppm')]
    seq += ['key rsk','run 1000000000',shot('after.ppm')]
    with open(out/'mmc.log','w') as err,open(out/'session.log','w') as log:
        proc=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=err,env=env,text=True)
        def wait_for(prefix):
            for line in proc.stdout:
                log.write(line);log.flush()
                if line.startswith(prefix):return
                if line.startswith(('ERROR','LIMIT','STRICT','POWER OFF')):raise RuntimeError(line.strip())
            raise RuntimeError('emulator exited before requested checkpoint')
        try:
            wait_for('READY')
            for c in seq:
                proc.stdin.write(c+'\n');proc.stdin.flush();wait_for('OK')
            proc.stdin.write('quit\n');proc.stdin.flush()
            for line in proc.stdout:log.write(line)
            if proc.wait():raise RuntimeError('emulator exited with an error')
        finally:
            if proc.poll() is None:proc.terminate();proc.wait()
    result=inspect(card)
    (out/'filesystem.json').write_text(json.dumps(result,indent=2)+'\n')
    (out/'trace-summary.json').write_text(json.dumps(summarize(out/'mmc.log'),indent=2)+'\n')
    if not result['fat_copies_identical'] or not result['entries']:
        raise RuntimeError('native formatter did not complete filesystem and directory initialization')
    if result['geometry']['boot_label'] != 'Memory card' or not result['geometry']['oem'].startswith('EPOC'):
        raise RuntimeError('capture did not have expected native EPOC format metadata')
    print('Filesystem parsed; confirm card-info.ppm displays the expected capacity and compare with a physical phone image.')
    print(json.dumps(result,indent=2))
if __name__=='__main__':main()
