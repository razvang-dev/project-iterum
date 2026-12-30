#!/usr/bin/env python3
"""Turn a zipped or unpacked game dump, or any folder, into a memory card
image, and read MMC IDs. The source is only read.
  game_card.py DUMP.zip|FOLDER [OUT.img]
The card is the smallest standard size that holds the files with 1 MiB to
spare. Every file is read back from the finished image and compared.
"""
import contextlib
import io
import mmap
import os
from pathlib import Path, PurePosixPath
import re
import sys
import tempfile
import zipfile
import zlib
from make_card import build, tree
from storage_client import StorageError

SIZES=(8,16,32,64,128,256,512,1024)
SPARE=1<<20
MUSIC=('.mp3','.aac')
MUSIC_MIB=16 # the N-Gage's Music player calls an 8 MB card "unavailable", even Nokia's own
# In place of a nokia.dat the dump does not have. The phone refuses a game without
# one; the core replaces this with one that belongs to the card's ID.
ABSENT=b'ITERUM-NO-NOKIA-DAT!'
LITTER={'__macosx','.ds_store','thumbs.db','desktop.ini'}

def crc7(data):
    c=0
    for b in data:
        for i in range(7,-1,-1):
            f=(c>>6^b>>i)&1;c=(c<<1&127)^(9 if f else 0)
    return c
def valid_cid(b):return len(b)==16 and b[15]==crc7(b[:15])<<1|1

def parse_mmc_id(text):
    """Card register order as 32 hex digits. Also takes the word order used in
    dump names, "05075817-6c0100c6-0b24184a-07000400", which the check byte
    tells apart. ValueError says what is wrong."""
    text=text.strip()
    named=re.search(r'\(mmc-id ([0-9a-f-]+)\)',text,re.I)
    if named:text=named.group(1)
    words=text.split('-')
    if len(words)==4 and all(re.fullmatch('[0-9a-fA-F]{1,8}',w) for w in words):digits=''.join(w.zfill(8) for w in words)
    else:digits=re.sub('[\\s:-]','',text)
    if not re.fullmatch('[0-9a-fA-F]{32}',digits):raise ValueError('An MMC ID is 32 hexadecimal digits.')
    straight=bytes.fromhex(digits);swapped=b''.join(straight[i:i+4] for i in (12,8,4,0))
    for b in (straight,swapped):
        if valid_cid(b):return b.hex().upper()
    raise ValueError('The check byte of this MMC ID is wrong. Compare it with the original.')
def format_mmc_id(cid):
    b=bytes.fromhex(cid);return '-'.join(b[i:i+4].hex() for i in (12,8,4,0))

class Item:
    """One file of a source. crc is None until it is known."""
    def __init__(self,size,opener,crc=None):self.size=size;self.open=opener;self.crc=crc
    def checksum(self):
        if self.crc is None:
            with self.open() as f:self.crc=crc_of(f)
        return self.crc
def crc_of(f):
    crc=0
    for blob in iter(lambda:f.read(1<<20),b''):crc=zlib.crc32(blob,crc)
    return crc

@contextlib.contextmanager
def opened(path):
    """(what to call it, {path parts: Item}, {path parts} of its folders)"""
    path=Path(path);found={};folders=set()
    if path.is_dir():
        # Choosing the System folder itself means the card it belongs to.
        top=('System',) if path.name.lower()=='system' else ();total=0
        def scan(folder,parts):
            nonlocal total
            for e in sorted(os.scandir(folder),key=lambda e:e.name):
                here=parts+(e.name,)
                if e.is_symlink() or is_litter(here):continue
                if e.is_dir():check_name(here);folders.add(here);scan(e.path,here)
                elif e.is_file():
                    check_name(here);size=e.stat().st_size;total+=size
                    if total>SIZES[-1]<<20 or len(found)>50000:raise StorageError('The folder holds more than a 1024 MB card can.')
                    found[here]=Item(size,lambda p=e.path:open(p,'rb'))
        try:scan(path,top)
        except OSError as e:raise StorageError(f'The folder could not be read: {e}')
        yield 'folder',found,folders;return
    try:
        with zipfile.ZipFile(path) as z:
            for e in z.infolist():
                name=e.filename.replace('\\','/');parts=PurePosixPath(name).parts
                if name.startswith('/') or not parts:raise StorageError('Unsafe or unusable file name: '+e.filename)
                if (e.external_attr>>16)&0o170000==0o120000:continue # symbolic link
                check_name(parts)
                if e.is_dir():folders.add(parts);continue
                if e.flag_bits&1:raise StorageError('The archive is password protected.')
                if parts in found:raise StorageError('Two files have the same name: '+name)
                found[parts]=Item(e.file_size,lambda e=e:z.open(e),e.CRC)
            yield 'archive',found,folders
    except (zipfile.BadZipFile,zlib.error,EOFError,NotImplementedError) as e:raise StorageError(f'This is not a readable .zip file ({e}).')
def check_name(parts):
    if any(p=='..' or re.search(r'[<>:"|?*\\\x00-\x1f]',p) or p.endswith((' ','.')) for p in parts):raise StorageError('Unsafe or unusable file name: '+'/'.join(parts))
def is_litter(parts):return any(p.lower() in LITTER for p in parts)

def is_card_image(parts,e):return parts[-1].lower().endswith(('.img','.bin','.mmc')) and e.size in [m<<20 for m in SIZES]

def only_image(files):
    images=[e for p,e in files.items() if is_card_image(p,e)]
    return images[0] if len(images)==1 and not any(q.lower()=='system' for p in files for q in p[:-1]) else None

def card_root(kind,files):
    """The folder that is the card's top level: the one holding System."""
    roots={parts[:i] for parts in files for i,p in enumerate(parts[:-1]) if p.lower()=='system'}
    if roots:
        depth=min(map(len,roots));top=[r for r in roots if len(r)==depth]
        if len(top)>1:raise StorageError('The '+kind+' has more than one game: '+', '.join('/'.join(r) for r in sorted(top)))
        return top[0]
    root=()
    if kind=='folder':return root # chosen on purpose, so its files go on as they are
    while True: # no System folder: leave out folders that only wrap the rest
        inside=[p[len(root):] for p in files];first={p[0] for p in inside}
        if len(first)!=1 or any(len(p)==1 for p in inside):return root
        root+=(first.pop(),)

def card_name(path):
    """Name for the image, without any MMC-ID label. The core takes such a
    label as a hint; a card made here is identified by its contents alone."""
    path=Path(path);name=path.name if path.is_dir() else path.stem
    if path.is_dir() and name.lower()=='system':name=path.resolve().parent.name
    name=re.sub(r'[\s_]*\(?MMC-ID[ _][0-9a-f-]+\)?','',name,flags=re.I).strip(' _')
    name=re.sub(r'(?<=[^\W\d_])_s(?=[ .)-]|$)',"'s",name) # Clancy_s: an apostrophe lost on the way
    return (name or 'game')+'.img'

def holds(image,text):
    with open(image,'rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:return m.find(text)>=0

def is_game(wanted):return any(len(p)>3 and p[0].lower()=='system' and p[1].lower()=='apps' and p[-1].lower().endswith('.app') for p in wanted)

def card_facts(image):
    """What is on a card: 'ecp' is the folder of a game with ECP copy protection
    (same marker files as the core), 'nokia' whether there is a nokia.dat."""
    from inspect_card import inspect,InvalidCard
    try:report=inspect(image)
    except (InvalidCard,UnicodeError,ValueError,IndexError):return {'ecp':None,'nokia':False,'blank':False,'files':None,'mib':os.path.getsize(image)>>20}
    markers={'nc.dat','cwivenc.dat','cis.dat','cwp.dat'};seen={}
    names=[e['path'].lower() for e in report['entries'] if e['type']=='file']
    for name in names:
        folder,_,leaf=name.rpartition('/')
        if leaf in markers:seen.setdefault(folder,set()).add(leaf)
    return {'ecp':next((k or '/' for k,v in seen.items() if v==markers),None),'nokia':'nokia.dat' in names,'blank':'nokia.dat' in names and holds(image,ABSENT),'files':len(names),'mib':report['image_bytes']>>20}

def wanted_files(kind,files):
    """({path parts on the card: Item}, folder of the source they come from)"""
    if not files:raise StorageError(f'The {kind} has no files.')
    root=card_root(kind,files);wanted={k[len(root):]:v for k,v in files.items() if k[:len(root)]==root};seen=set()
    for parts in wanted:
        key='/'.join(parts).casefold()
        if key in seen:raise StorageError('Two files have the same name on a memory card: '+'/'.join(parts))
        seen.add(key)
    return wanted,root

def differences(path,image):
    """Files of the source that are missing or altered on the card, sorted. An
    unreadable card counts as wholly altered."""
    try:stored={n.lower():(len(b),zlib.crc32(b)) for n,b in tree(image) if b is not None}
    except Exception:stored={}
    with opened(path) as (kind,everything,_):
        files={k:v for k,v in everything.items() if not is_litter(k)};whole=only_image(files)
        if whole:
            with open(image,'rb') as f:return [] if crc_of(f)==whole.checksum() else ['the card image']
        ours=Path(str(image)+'.iterum-original-nokia.dat') # the dump's own, where the card has one of ours
        if ours.is_file() and 'nokia.dat' in stored:b=ours.read_bytes();stored['nokia.dat']=(len(b),zlib.crc32(b))
        return sorted('/'.join(k) for k,v in wanted_files(kind,files)[0].items() if stored.get('/'.join(k).lower())!=(v.size,v.checksum()))

def build_card(path,out,progress=None):
    """Make the card image OUT from a .zip or folder and return {'mib','files',
    'bytes','ignored'}. OUT is replaced only by a complete, verified image."""
    say=progress or (lambda _:None);out=Path(out);temp=None
    try:
        with opened(path) as (kind,everything,folders),tempfile.TemporaryDirectory(prefix='iterum-dump-') as d:
            files={k:v for k,v in everything.items() if not is_litter(k)};whole=only_image(files)
            fd,temp=tempfile.mkstemp(prefix='.iterum-',suffix='.img',dir=out.parent);os.close(fd);temp=Path(temp)
            def copy(item,target,mode):
                crc=size=0
                with item.open() as src,target.open(mode) as dst:
                    for blob in iter(lambda:src.read(1<<20),b''):dst.write(blob);crc=zlib.crc32(blob,crc);size+=len(blob)
                item.size,item.crc=size,crc # what was read, should a file have changed meanwhile
            def finish(info):
                nonlocal temp
                with contextlib.suppress(OSError):temp.chmod(0o644)
                os.replace(temp,out);temp=None;return info
            if whole:
                say('Copying the card image...');copy(whole,temp,'wb')
                return finish({'mib':whole.size>>20,'files':1,'bytes':whole.size,'ignored':len(everything)-1})
            wanted,root=wanted_files(kind,files)
            if is_game(wanted) and not any(len(p)==1 and p[0].lower()=='nokia.dat' for p in wanted):wanted[('nokia.dat',)]=Item(len(ABSENT),lambda:io.BytesIO(ABSENT))
            if sum(e.size for e in wanted.values())+SPARE>SIZES[-1]<<20:raise StorageError('The files need more than a 1024 MB card.')
            say('Reading the files...')
            for parts in folders: # a game may expect its empty folders
                if parts[:len(root)]==root and len(parts)>len(root) and not is_litter(parts):Path(d).joinpath(*parts[len(root):]).mkdir(parents=True,exist_ok=True)
            for parts,e in wanted.items():
                target=Path(d).joinpath(*parts);target.parent.mkdir(parents=True,exist_ok=True);copy(e,target,'xb')
            total=sum(e.size for e in wanted.values())
            smallest=MUSIC_MIB if any(parts[-1].lower().endswith(MUSIC) for parts in wanted) else 0
            for mib in SIZES:
                if total+SPARE>mib<<20 or mib<smallest:continue
                say(f'Creating a {mib} MB card...')
                note=io.StringIO()
                try:
                    with contextlib.redirect_stdout(note):build(d,temp,mib)
                except SystemExit as e:
                    if 'does not fit' in str(e):continue
                    raise StorageError(str(e))
                used,clusters=map(int,re.search(r'(\d+) of (\d+) used',note.getvalue()).groups())
                if (clusters-used)*(((mib<<20)-(1<<17))//clusters)>=SPARE:break
            else:raise StorageError('The files do not fit on a 1024 MB card.')
            say('Checking the card...')
            stored={n:(len(b),zlib.crc32(b)) for n,b in tree(temp) if b is not None}
            if stored!={'/'.join(p):(e.size,e.crc) for p,e in wanted.items()}:raise StorageError(f'The finished card does not match the {kind}.')
            return finish({'mib':mib,'files':len(wanted),'bytes':total,'ignored':len(everything)-len(wanted)})
    except (zipfile.BadZipFile,zlib.error,EOFError,NotImplementedError) as e:raise StorageError(f'This is not a readable .zip file ({e}).')
    except (ValueError,OSError) as e:raise StorageError(str(e))
    finally:
        if temp:temp.unlink(missing_ok=True)

if __name__=='__main__':
    if len(sys.argv) not in (2,3):raise SystemExit(__doc__)
    out=sys.argv[2] if len(sys.argv)==3 else str(Path(sys.argv[1]).resolve().parent/card_name(sys.argv[1]))
    if os.path.exists(out):raise SystemExit(out+' already exists')
    try:info=build_card(sys.argv[1],out,print)
    except (StorageError,OSError) as e:raise SystemExit(str(e))
    print(f"{out}: {info['mib']} MiB, {info['files']} files, {info['bytes']} bytes, verified")
