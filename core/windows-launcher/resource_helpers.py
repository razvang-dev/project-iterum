"""Icon and version resource helpers for the standard Windows launcher."""
import struct as S
import re
from pathlib import Path

def align(n,a=4):return (n+a-1)//a*a
def z(s):return s.encode('utf-16le')+b'\0\0'
def pack(fmt,*x):return S.pack('<'+fmt,*x)
def pad(b,a=4):return b+b'\0'*(align(len(b),a)-len(b))

def version_resource():
    launcher=Path(__file__).resolve().parents[1]/'tools/iterum_launcher.py'
    version=re.search(r"^VERSION='v(\d+)\.(\d+)(?:\.(\d+))?(?:-\w+)?'",launcher.read_text(encoding='utf8'),re.M)
    major,minor,patch=(int(x or 0) for x in version.groups())
    version_string=f'{major}.{minor}.{patch}.0'
    ms=(major<<16)|minor
    ls=patch<<16
    def block(key,value=b'',children=(),kind=0,count=None):
        b=pad(pack('HHH',0,(len(value)//2 if kind else len(value)) if count is None else count,kind)+z(key))
        b=pad(b+value)
        for child in children:b=pad(b+child)
        return pack('H',len(b))+b[2:]
    strings={'CompanyName':'RazvanG','FileDescription':'Project ITERUM: N-Gage Once More','FileVersion':version_string,
             'InternalName':'ITERUM','OriginalFilename':'ITERUM.exe','ProductName':'Project ITERUM',
             'ProductVersion':version_string,'LegalCopyright':'RazvanG'}
    st=block('040904B0',children=[block(k,z(v),kind=1) for k,v in strings.items()],kind=1)
    sf=block('StringFileInfo',children=[st],kind=1)
    vf=block('VarFileInfo',children=[block('Translation',pack('HH',0x409,1200))],kind=1)
    fixed=pack('13I',0xfeef04bd,0x10000,ms,ls,ms,ls,0x3f,0,0x40004,1,0,0,0)
    return block('VS_VERSION_INFO',fixed,[sf,vf])

def icon_resources(ico):
    b=ico.read_bytes()
    reserved,typ,count=S.unpack_from('<HHH',b)
    assert (reserved,typ)==(0,1)
    group=bytearray(pack('HHH',0,1,count)); res={}
    for i in range(count):
        w,h,col,r,planes,bits,length,offset=S.unpack_from('<BBBBHHII',b,6+16*i)
        n=i+1;res[n]={0x409:b[offset:offset+length]}
        group+=pack('BBBBHHIH',w,h,col,r,planes,bits,length,n)
    return {3:res,14:{1:{0x409:bytes(group)}},16:{1:{0x409:version_resource()}}}

def resource_section(tree,rsrc_rva):
    buf=bytearray(); leaves=[]
    def allocate(n):
        buf.extend(b'\0'*(align(len(buf))-len(buf)));p=len(buf);buf.extend(bytes(n));return p
    def directory(d):
        off=allocate(16+8*len(d))
        S.pack_into('<IIHHHH',buf,off,0,0,0,0,0,len(d))
        for i,(key,value) in enumerate(sorted(d.items())):
            if isinstance(value,dict): target=directory(value)|0x80000000
            else:
                target=allocate(16); leaves.append((target,value))
            S.pack_into('<II',buf,off+16+8*i,key,target)
        return off
    assert directory(tree)==0
    for off,value in leaves:
        data=allocate(len(value));buf[data:data+len(value)]=value
        S.pack_into('<IIII',buf,off,rsrc_rva+data,len(value),0,0)
    return bytes(buf)

