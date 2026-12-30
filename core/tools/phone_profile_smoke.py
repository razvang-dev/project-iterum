#!/usr/bin/env python3
"""Exercise default persistent profiles with owner-supplied firmware, zero guest ticks."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

BASE=Path(__file__).resolve().parent.parent
FIRMWARE={'nem4':('nem440.3c1','nem440.326'),'rh29':('RH2941.0C1','RH2941.026')}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--firmware-dir',type=Path,required=True)
    a=p.parse_args()
    exe=BASE/'build'/'iterum'
    if not exe.is_file(): exe=BASE/'bin'/'iterum-linux-x86_64'
    clean={k:v for k,v in os.environ.items() if not k.startswith('ITERUM_')}
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        env=dict(clean,ITERUM_STATE_DIR=str(root/'profiles'),ITERUM_RTC_MODE='deterministic')
        def run(board='nem4', overrides=None, opts=None, success=True):
            mcu,ppm=(a.firmware_dir.resolve()/f for f in FIRMWARE[board]) if opts is None else opts
            result=subprocess.run([str(exe),board,str(mcu),str(ppm),str(root/'rom.dec'),'0','bringup'],
                                  env=dict(env,**(overrides or {})),capture_output=True,text=True)
            if (result.returncode==0)!=success:
                raise AssertionError(result.stdout+result.stderr)
            return result.stderr
        initial=run()
        state=next((root/'profiles'/'nem4').rglob('default.iflash'))
        assert state.with_suffix('.iflash.clock').is_file() and 'PROVISION:' in initial
        assert 'FLASH STATE loaded:' in run() and state.is_file()
        print('PASS default handset state and RTC persisted and reused')
        mcu,ppm=(a.firmware_dir.resolve()/f for f in FIRMWARE['nem4'])
        shutil.copyfile(mcu,root/'renamed.mcu'); shutil.copyfile(ppm,root/'renamed.ppm')
        assert str(state) in run(opts=(root/'renamed.mcu',root/'renamed.ppm'))
        print('PASS same decoded firmware after renaming selects same handset')
        assert str(state) not in run('rh29')
        assert next((root/'profiles'/'rh29').rglob('default.iflash')).is_file()
        print('PASS board isolation')
        assert 'second.iflash' in run(overrides={'ITERUM_DEVICE_PROFILE':'second'})
        assert (state.parent/'second.iflash').is_file()
        print('PASS named independent virtual handset')
        before={str(p):p.read_bytes() for p in (root/'profiles').rglob('*.iflash*') if p.is_file()}
        assert 'disposable fresh mode' in run(overrides={'ITERUM_FRESH':'1'})
        assert all(Path(k).read_bytes()==v for k,v in before.items())
        print('PASS disposable mode does not affect saved profiles')
        assert 'mutually exclusive' in run(overrides={'ITERUM_FRESH':'1','ITERUM_FLASH_STATE':str(state)},success=False)
        print('PASS contradictory modes rejected')
        lock=Path(str(state)+'.lock'); lock.mkdir()
        assert 'already in use' in run(success=False)
        lock.rmdir()
        print('PASS concurrent/stale profile lock refused')
        assert 'mismatch' in run('rh29',{'ITERUM_FLASH_STATE':str(state)},success=False)
        print('PASS incompatible firmware state refused')
        assert 'must be separate' in run(overrides={'ITERUM_FLASH_STATE':str(mcu)},success=False)
        print('PASS firmware path collision refused')
        assert 'must contain' in run(overrides={'ITERUM_DEVICE_PROFILE':'../bad'},success=False)
        print('PASS unsafe profile name refused')
        assert 'FLASH STATE loaded:' in run(overrides={'ITERUM_FLASH_STATE':str(state)})
        print('PASS explicit legacy flash-state override')
    print('11 phone profile checks passed')

if __name__=='__main__':
    main()
