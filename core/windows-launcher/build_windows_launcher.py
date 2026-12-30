#!/usr/bin/env python3
"""Package ITERUM using distlib's compiled AMD64 Windows GUI launcher.

Preserve its PE header, section layout, imports, exception/relocation tables
and machine code. Replace only the existing resource section (same size;
original application manifest preserved) and append a standard distlib
relative-interpreter shebang plus a Python zipapp.
"""
from pathlib import Path
import io
import struct as S
import sys
import zipfile
import resource_helpers as resources

HERE=Path(__file__).resolve().parent
SHEBANG=b'#!<launcher_dir>\\runtime\\pythonw.exe -E -s -B\n'
MAIN='''from pathlib import Path
import os
import sys
import traceback

base = Path(sys.argv[0]).resolve().parent
try:
    os.chdir(base)
    sys.path.insert(0, str(base / "tools"))
    from windows_bootstrap import main
except Exception:
    import ctypes
    ctypes.windll.user32.MessageBoxW(None, "ITERUM could not load its launcher files. Extract the complete Windows folder.\\n\\n" + traceback.format_exc(), "Project ITERUM", 0x10)
    raise SystemExit(1)

raise SystemExit(main())
'''

def pe_sections(b):
    pe=S.unpack_from('<I',b,0x3c)[0]
    assert b[:2]==b'MZ' and b[pe:pe+4]==b'PE\0\0'
    machine,nsec,_,_,_,optlen,_=S.unpack_from('<HHIIIHH',b,pe+4)
    opt=pe+24
    assert machine==0x8664 and S.unpack_from('<H',b,opt)[0]==0x20b
    assert S.unpack_from('<H',b,opt+68)[0]==2
    sections={}
    for i in range(nsec):
        offset=opt+optlen+i*40
        name,vs,rva,size,raw=S.unpack_from('<8sIIII',b,offset)
        sections[name.rstrip(b'\0')]=(vs,rva,size,raw)
    return sections,opt

def original_manifest(b,rsrc):
    vs,rva,size,raw=rsrc
    section=b[raw:raw+size]
    def entries(off):
        named,ids=S.unpack_from('<HH',section,off+12)
        return [S.unpack_from('<II',section,off+16+i*8) for i in range(named+ids)]
    def dir_child(off,identity):
        tag=dict(entries(off))[identity]
        assert tag&0x80000000
        return tag&0x7fffffff
    t=dir_child(0,24)
    out={}
    for ident,ref in entries(t):
        sub={}
        for lang,leaf in entries(ref&0x7fffffff):
            assert not leaf&0x80000000
            data,n,_,_=S.unpack_from('<IIII',section,leaf)
            sub[lang]=section[data-rva:data-rva+n]
        out[ident]=sub
    return out

def make_resources(stub,ico):
    sections,opt=pe_sections(stub)
    vs,rva,size,raw=sections[b'.rsrc']
    tree=resources.icon_resources(ico)
    # Keep the common 16-128 px images, avoiding growth beyond the existing
    # compiled resource section. The full high-res .ico remains beside ITERUM.
    group=tree[14][1][0x409]
    count=S.unpack_from('<H',group,4)[0]
    selected=[]
    for i in range(count):
        entry=group[6+14*i:6+14*(i+1)]
        w,h=entry[:2]
        if 0<w<=128 and 0<h<=128:
            selected.append(entry)
    ids={S.unpack_from('<H',entry,12)[0] for entry in selected}
    tree[3]={k:v for k,v in tree[3].items() if k in ids}
    tree[14]={1:{0x409:S.pack('<HHH',0,1,len(selected))+b''.join(selected)}}
    tree[24]=original_manifest(stub,(vs,rva,size,raw))
    res=resources.resource_section(tree,rva)
    assert len(res)<=min(vs,size), (len(res),vs,size)
    # No new sections and no changes to the loader-critical headers.
    fixed=bytearray(stub)
    fixed[raw:raw+size]=res+b'\0'*(size-len(res))
    assert len(fixed)==len(stub)
    assert fixed[:raw]==stub[:raw] and fixed[raw+size:]==stub[raw+size:]
    return bytes(fixed)

def build(out,ico,stub_path=HERE/'distlib-w64.exe'):
    stub=stub_path.read_bytes()
    fixed=make_resources(stub,ico)
    buf=io.BytesIO()
    with zipfile.ZipFile(buf,'w',compression=zipfile.ZIP_STORED) as z:
        for name,data in [('__main__.py',MAIN.encode('utf-8')),('DISTLIB-LICENSE.txt',(HERE/'DISTLIB-LICENSE.txt').read_bytes())]:
            info=zipfile.ZipInfo(name,(2026,12,29,0,0,0))
            z.writestr(info,data)
    out.write_bytes(fixed+SHEBANG+buf.getvalue())
    with zipfile.ZipFile(out) as z:
        assert z.testzip() is None and z.read('__main__.py').decode()==MAIN
    print(f'Built {out}: {out.stat().st_size:,} bytes (standard distlib Windows GUI launcher)')

if __name__=='__main__':
    if len(sys.argv)!=3:raise SystemExit('usage: build_windows_launcher.py OUT.exe ITERUM.ico')
    build(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())
