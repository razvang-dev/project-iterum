#!/usr/bin/env python3
"""Read-only format inspection and unformatted image creation tests."""
import hashlib
import pathlib
import struct
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent/'tools'))
from make_card import raw, blank, build, tree
from native_presets import catalog, clone, PRESETS
from inspect_card import inspect, compare, InvalidCard

from game_card import build_card,card_name,differences,parse_mmc_id,format_mmc_id
from storage_client import StorageError,card_id_of
import zipfile
checks=0
def check(value,description):
    global checks
    assert value,description
    checks+=1

with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d)
    for mib in (8,16,32,64,128):
        card=p/f'raw{mib}.img'; raw(mib,card)
        with card.open('rb') as f:
            check(card.stat().st_size==mib*1048576,'raw size')
            check(all(b==b'\xff'*len(b) for b in iter(lambda:f.read(1048576),b'')),'raw erased')
        try: inspect(card)
        except InvalidCard: check(True,'unformatted card correctly rejected')
        else: check(False,'unformatted card unexpectedly parsed')
        try: raw(mib,card)
        except FileExistsError: check(True,'no overwrite')
        else: check(False,'existing image was overwritten')
        card.unlink()
    a,b=p/'a.img',p/'b.img'
    src=p/'files';src.mkdir();(src/'Test directory').mkdir();(src/'Test directory'/'probe.txt').write_bytes(b'probe')
    build(src,a,8);r=inspect(a)
    check(r['layout']=='partitioned' and r['geometry']['fat_type']=='FAT16','FAT16 MBR geometry')
    check(r['fat_copies_identical'],'FAT copies equal')
    check(r['volume_labels']==['ITERUM'],'volume label')
    check([e['path'] for e in r['entries']]==['Test directory','Test directory/probe.txt'],'long names and nested directory')
    check(r['entries'][1]['sha256']==hashlib.sha256(b'probe').hexdigest(),'file content digest')
    (src/'Test directory'/'probe.txt').write_bytes(b'changed')
    build(src,b,8);c=compare(a,b)
    check(not c['only_first'] and not c['only_second'],'same directory structure')
    check('sha256' in c['common_metadata_differences']['Test directory/probe.txt'],'content change detected')
    # Minimal independent FAT12 superfloppy with an ordinary short-name file.
    x=bytearray(8*1048576);x[:3]=b'\xeb\x3c\x90';x[3:11]=b'TEST    '
    struct.pack_into('<HBHBHHBHHH',x,11,512,8,1,2,512,16384,0xf8,6,32,16)
    x[510:512]=b'\x55\xaa';fat=bytes([0xf8,0xff,0xff,0xff,0x0f])
    for s in (1,7):x[s*512:s*512+len(fat)]=fat
    root=13*512;x[root:root+11]=b'PROBE   TXT';x[root+11]=0x20
    struct.pack_into('<HI',x,root+26,2,4);x[45*512:45*512+4]=b'TEST'
    fat12=p/'fat12.img';fat12.write_bytes(x);r=inspect(fat12)
    check(r['layout']=='superfloppy' and r['geometry']['fat_type']=='FAT12','FAT12 superfloppy geometry')
    check(r['entries'][0]['path']=='PROBE.TXT' and r['entries'][0]['sha256']==hashlib.sha256(b'TEST').hexdigest(),'FAT12 file')
    original=hashlib.sha256(fat12.read_bytes()).hexdigest();inspect(fat12)
    check(hashlib.sha256(fat12.read_bytes()).hexdigest()==original,'inspection is read-only')
    # Clone each qualified preset exactly, keep the capture immutable and
    # ensure native preset creation can never silently overwrite or substitute.
    for key, meta in catalog().items():
        board, mib = key.split('-'); mib=int(mib)
        card=p/f'{key}.img'
        blank(mib, card, board)
        check(card.stat().st_size==meta['bytes'],'native size')
        check(hashlib.sha256(card.read_bytes()).hexdigest()==meta['sha256'],'exact preset SHA-256')
        r=inspect(card)
        check(r['geometry']==meta['geometry'],'native geometry')
        check(r['entries']==meta['entries'],'all native metadata')
        check(r['fat_copies_identical'],'native FAT copies')
        check([n for n,v in tree(card)]==[e['path']+'/' for e in r['entries']],'native listing')
        try: blank(mib,card,board)
        except FileExistsError: check(True,'no overwrite of native image')
        else: check(False,'native image overwritten')
        check(hashlib.sha256(card.read_bytes()).hexdigest()==meta['sha256'],'existing image preserved')
        card.unlink()
        sidecar=pathlib.Path(str(card)+'.iterum-cid');sidecar.write_text('old identity')
        try: blank(mib,card,board)
        except FileExistsError: check(not card.exists(),'stale sidecar blocks a fresh native clone')
        else: check(False,'stale card identity could be inherited')
        sidecar.unlink()
    missing=p/'missing-library';missing.mkdir()
    try: clone(8,p/'missing.img','nem4',root=missing)
    except ValueError: check(not (p/'missing.img').exists(),'missing capture fails closed')
    else: check(False,'fabricated missing preset')
    # Invalid checksum must fail without leaving a partial output or
    # overwriting existing media.
    import gzip,json
    fixture=missing/'nem4-8.img.gz'
    with gzip.open(fixture,'wb') as f:f.write(b'\xff'*(8*1048576))
    (missing/'manifest.json').write_text(json.dumps({'nem4-8':{'bytes':8*1048576,'sha256':'0'*64}}))
    try: clone(8,p/'bad.img','nem4',root=missing)
    except ValueError: check(not (p/'bad.img').exists(),'corrupt capture fails closed')
    else: check(False,'corrupt capture copied')
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d)
    def dump(name,members):
        with zipfile.ZipFile(p/name,'w',zipfile.ZIP_DEFLATED) as z:
            for n,b in members.items():z.writestr(n,b)
        return p/name
    def refused(path,why):
        out=p/'refused.img'
        try:build_card(path,out)
        except StorageError as e:check(why in str(e),f'{why}: {e}')
        else:check(False,'accepted: '+why)
        check(not out.exists() and not list(p.glob('.iterum-*')),'nothing left behind after '+why)
    big=bytes(range(256))*4096*9 # 9 MiB
    files={'System/Apps/6R01/6R01.app':b'app','System/Apps/6R01/A long data file name.dat':big,'nokia.dat':b'x'*20,'empty.bin':b''}
    # wrapped in a folder, with a note beside it and archiver litter
    z=dump('Game (MMC-ID 1-2-3-4).zip',{'readme.txt':b'note','__MACOSX/x':b'',**{'Game/'+k:v for k,v in files.items()}})
    info=build_card(z,p/'game.img')
    check(info['mib']==16 and (p/'game.img').stat().st_size==16<<20,'smallest card with room to spare')
    check({k:v for k,v in tree(p/'game.img') if v is not None}==files,'every file on the card, from the game folder')
    check(info['ignored']==2,'files outside the game folder counted')
    check(build_card(dump('tiny.zip',{'a.txt':b'1'}),p/'tiny.img')['mib']==8 and build_card(dump('song.zip',{'Song.MP3':b'1'}),p/'song.img')['mib']==16,'a card with music is at least the size the Music player takes')
    build_card(dump('flat.zip',files),p/'flat.img');check({k:v for k,v in tree(p/'flat.img') if v is not None}==files,'files at the top of the archive')
    check(differences(p/'flat.zip',p/'flat.img')==[],'card matches its archive')
    image=(p/'flat.img').read_bytes();info=build_card(dump('image.zip',{'card.img':image}),p/'copy.img')
    check((p/'copy.img').read_bytes()==image and info['mib']==16,'archived card image taken as it is')
    check(differences(p/'image.zip',p/'copy.img')==[],'card image matches its archive')
    hurt=bytearray(image);hurt[hurt.find(big[:4096])+700]^=1;(p/'hurt.img').write_bytes(hurt)
    check(differences(p/'flat.zip',p/'hurt.img')==['System/Apps/6R01/A long data file name.dat'] and differences(p/'image.zip',p/'hurt.img')==['the card image'],'one altered byte found and named')
    (p/'junk.img').write_bytes(b'junk');check(len(differences(p/'flat.zip',p/'junk.img'))==4,'unreadable card is wholly altered')
    refused(dump('two.zip',{'A/System/a':b'1','B/System/b':b'2'}),'more than one')
    refused(dump('up.zip',{'../System/a':b'1'}),'Unsafe')
    refused(dump('case.zip',{'System/a':b'1','System/A':b'2'}),'same name')
    r=p/'Folder game (MMC-ID 1-2-3-4)';inner=r/'Inner'
    for n,b in files.items():(inner/n).parent.mkdir(parents=True,exist_ok=True);(inner/n).write_bytes(b)
    (inner/'System/temp').mkdir();(r/'note.txt').write_bytes(b'x');(inner/'Thumbs.db').write_bytes(b'x');(inner/'link').symlink_to(p)
    check(card_name(r)=='Folder game.img' and card_name(inner/'System')=='Inner.img','image name from the folder')
    info=build_card(r,p/'folder.img');got=dict(tree(p/'folder.img'))
    check({k:v for k,v in got.items() if v is not None}==files and 'System/temp/' in got and info['ignored']==1,'folder: game found inside, empty folder kept')
    check(differences(r,p/'folder.img')==[] and differences(p/'flat.zip',p/'folder.img')==[],'folder and archive give the same card')
    build_card(inner/'System',p/'sys.img');check({k for k,v in tree(p/'sys.img') if v is not None}=={k for k in files if k.startswith('System')}|{'nokia.dat'},'System folder itself chosen, nokia.dat added')
    (inner/'nokia.dat').write_bytes(b'y'*20);check(differences(r,p/'folder.img')==['nokia.dat'],'later change in the folder noticed')
    o=p/'plain';(o/'Sounds').mkdir(parents=True);(o/'Sounds/a.mp3').write_bytes(b'mp3');build_card(o,p/'plain.img');check({k for k,v in tree(p/'plain.img') if v is not None}=={'Sounds/a.mp3'},'ordinary folder copied as it is')
    (p/'nothing').mkdir();refused(p/'nothing','no files')
    refused(dump('none.zip',{}),'no files')
    (p/'bad.zip').write_bytes(b'not a zip');refused(p/'bad.zip','not a readable')
    check(card_name('Game v1 (MMC-ID 1-2-3-4) (Retail).zip')=='Game v1 (Retail).img' and card_name('(MMC-ID 1-2-3-4).zip')=='game.img','MMC-ID label left out of the image name')
    raw_id='070004000B24184A6C0100C605075817'
    check(parse_mmc_id(raw_id)==raw_id and parse_mmc_id('07 00 04 00 0b 24 18 4a 6c 01 00 c6 05 07 58 17')==raw_id,'raw MMC ID')
    check(format_mmc_id(raw_id)=='05075817-6c0100c6-0b24184a-07000400' and parse_mmc_id(format_mmc_id(raw_id))==raw_id,'MMC-ID word order')
    check(parse_mmc_id('5075817-6c0100c6-b24184a-7000400')==raw_id,'missing leading zeroes')
    check(parse_mmc_id('050758176c0100c60b24184a07000400')==raw_id,'word order without dashes')
    for text,source in (('manual CID; nokia.dat verified','entered by hand'),('automatic ECP CID (/a/), token 00; nokia.dat verified manufacturer 07','ECP data, confirmed by nokia.dat'),
        ('non-ECP CID recovered from nokia.dat; 5 candidate hashes in 1 s; OEM/revision/serial/date synthetic','nokia.dat'),('non-ECP CID recovered from verified digest cache; OEM/revision/serial/date synthetic','nokia.dat'),
        ('ordinary synthetic CID (no ECP file set)','generic, not a game card ID'),('generic synthetic CID (automatic identification off)','generic, not a game card ID')):
        check(card_id_of(text+'; raw CID 07 00')==('0700',source),'ID source: '+text)
    for bad in ('','12',raw_id[:-2]+'19','zz'*16):
        try:parse_mmc_id(bad)
        except ValueError:check(True,'bad ID refused')
        else:check(False,'bad ID accepted: '+bad)
print(f'{checks} card-tool checks passed')
