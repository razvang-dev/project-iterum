#!/usr/bin/env python3
"""Validate the compiled stub, resource-only modifications and executable zipapp."""
import subprocess
from pathlib import Path
import tempfile
import zipfile
import sys
import build_windows_launcher as builder
from hashlib import sha256

exe=Path(sys.argv[1]).resolve()
stub=(builder.HERE/'distlib-w64.exe').read_bytes()
app=exe.read_bytes()
assert sha256(stub).hexdigest()=='55b21889fd3d28799b834fba3d29482e7aa1b0519864b790e3914af7cdda666b'
sections,opt=builder.pe_sections(stub)
actual,aopt=builder.pe_sections(app)
assert sections==actual and opt==aopt
_,_,n,off=sections[b'.rsrc']
assert app[:off]==stub[:off] and app[off+n:len(stub)]==stub[off+n:]
assert builder.original_manifest(app,actual[b'.rsrc'])==builder.original_manifest(stub,sections[b'.rsrc'])
assert app[len(stub):len(stub)+len(builder.SHEBANG)]==builder.SHEBANG
with zipfile.ZipFile(exe) as z:
    assert z.testzip() is None and z.namelist()==['__main__.py','DISTLIB-LICENSE.txt']
    assert z.read('DISTLIB-LICENSE.txt')==(builder.HERE/'DISTLIB-LICENSE.txt').read_bytes()
# Python executes the appended archive in exactly the form used by the
# standard Windows launcher. Mock the GUI entry point on the Linux host.
with tempfile.TemporaryDirectory(prefix='ITERUM test é ') as d:
    base=Path(d)
    target=base/'ITERUM.exe'
    target.write_bytes(app)
    tools=base/'tools';tools.mkdir()
    (tools/'windows_bootstrap.py').write_text('''
import os,sys
from pathlib import Path
def main():
    base=Path(sys.argv[0]).resolve().parent
    assert Path.cwd()==base
    assert Path(__file__).resolve().parent==base/'tools'
    print('ITERUM entry point called')
    return 0
''')
    r=subprocess.run([sys.executable,'-E','-s','-B',str(target)],cwd='/',capture_output=True,text=True,check=True)
    assert r.stdout.strip()=='ITERUM entry point called',r
print('Standard stub PE bytes, Win32 manifest, relocations and import layout preserved; relative shebang and executable ZIP entry point PASS')
