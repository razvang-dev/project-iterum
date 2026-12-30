#!/usr/bin/env python3
"""Verify every bundled native template is accepted by the real MMC loader.

Requires the original firmware pair for each board. Creates independent,
temporary copies only. No guest instructions or game execution.
"""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
from native_presets import catalog, clone

BASE=Path(__file__).resolve().parent.parent
FIRMWARE={'nem4':('nem440.3c1','nem440.326'),'rh29':('RH2941.0C1','RH2941.026')}

def digest(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for b in iter(lambda:f.read(1048576),b''):h.update(b)
    return h.hexdigest()

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--firmware-dir',type=Path,required=True)
    a=p.parse_args()
    exe=BASE/'build'/'iterum'
    if not exe.is_file():exe=BASE/'bin'/'iterum-linux-x86_64'
    env={k:v for k,v in os.environ.items() if not k.startswith('ITERUM_')}
    env['ITERUM_FRESH']='1'
    with tempfile.TemporaryDirectory() as d:
        root=Path(d)
        for key,meta in sorted(catalog().items()):
            board,mib=key.split('-')
            mcu,ppm=(a.firmware_dir/f for f in FIRMWARE[board])
            image=root/(key+'.img');clone(int(mib),image,board)
            cmd=[str(exe),board,str(mcu),str(ppm),str(root/'rom.dec'),'0','bringup']
            sidecar=Path(str(image)+'.iterum-cid')
            for mode in ('ro','rw'):
                result=subprocess.run(cmd,env=dict(env,ITERUM_CARD=str(image),ITERUM_CARD_MODE=mode),
                                      capture_output=True,text=True,check=True)
                assert 'retired=0 ' in result.stdout, f'{key} guest unexpectedly executed'
                identity=next(s for s in result.stderr.splitlines() if s.startswith('CARD ID:'))
                assert 'ordinary synthetic CID' in identity,identity
                assert digest(image)==meta['sha256'],f'{key} image changed'
                assert sidecar.is_file()==(mode=='rw'),f'{key} identity sidecar policy'
                print(f'{key} {mode}: accepted, exact size and SHA-256, {identity.split(";")[0]}')
            image.unlink()
            sidecar.unlink()
if __name__=='__main__':main()
