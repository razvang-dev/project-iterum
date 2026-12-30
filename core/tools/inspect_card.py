#!/usr/bin/env python3
"""Read-only MMC inspection for comparing genuine phone-formatted card images.
Outputs JSON; never repairs, formats, mounts or writes the source image.
Recognizes FAT12/16, either a partition or a superfloppy. FAT32 is reported
as unsupported for this qualification workflow.
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path

class InvalidCard(ValueError):
    pass

def require(ok, msg):
    if not ok:
        raise InvalidCard(msg)

def u16(buf, offset):
    return struct.unpack_from('<H', buf, offset)[0]

def u32(buf, offset):
    return struct.unpack_from('<I', buf, offset)[0]

def shortname(e):
    raw = bytearray(e[:11])
    if raw[0] == 0x05:
        raw[0] = 0xe5
    base, ext = raw[:8].decode('cp437').rstrip(), raw[8:].decode('cp437').rstrip()
    # NT lowercase bits (some firmwares use them instead of a long name).
    if e[12] & 8: base = base.lower()
    if e[12] & 16: ext = ext.lower()
    return base + ('.' + ext if ext else '')

def lfn_checksum(e):
    x = 0
    for b in e[:11]:
        x = ((x >> 1) | ((x & 1) << 7)) + b & 255
    return x

class Card:
    def __init__(self, f, length):
        self.f, self.length = f, length
        require(length >= 512 and length % 512 == 0, 'image is not an exact number of sectors')
        self.bounds = None
        self.entries = []
        self.dirs = set()
        self.volume_labels = []
        self.fat = b''
    def read(self, at, count):
        require(0 <= at <= self.length and 0 <= count <= self.length-at, 'read outside image')
        self.f.seek(at)
        b = self.f.read(count)
        require(len(b) == count, 'short image read')
        return b
    def parse_bpb(self, start, extent):
        b = self.read(start*512, 512)
        if b[510:512] != b'\x55\xaa' or b[0] not in (0xeb,0xe9):
            return None
        size, spc, reserved = u16(b,11), b[13], u16(b,14)
        tables, roots, total, fat_size = b[16], u16(b,17), u16(b,19) or u32(b,32), u16(b,22)
        if size != 512 or spc not in (1,2,4,8,16,32,64,128) or not reserved or not (1 <= tables <= 4) or not total or total > extent:
            return None
        if not roots or not fat_size:
            if not roots and not fat_size:
                return {'unsupported': 'FAT32 or unsupported extended FAT BPB'}
            return None
        rootsec = (roots*32+511)//512
        overhead = reserved + tables*fat_size + rootsec
        if overhead >= total:
            return None
        n = (total-overhead)//spc
        if not 1 <= n < 65525:
            return None
        kind = 12 if n < 4085 else 16
        if (n+2)*kind > fat_size*512*8:
            return None
        return dict(start_sector=start,total_sectors=total,sector_bytes=512,
                    sectors_per_cluster=spc,reserved_sectors=reserved,fat_count=tables,
                    fat_sectors=fat_size,root_entries=roots,root_sectors=rootsec,
                    data_clusters=n,fat_type='FAT'+str(kind), media_byte=b[21],
                    sectors_per_track=u16(b,24),heads=u16(b,26),hidden_sectors=u32(b,28),
                    oem=b[3:11].decode('latin1'),boot_label=b[43:54].decode('latin1').rstrip(),
                    filesystem_type_text=b[54:62].decode('latin1').rstrip(),
                    serial=f'{u32(b,39):08x}' if b[38] == 0x29 else None,
                    boot_sector_sha256=hashlib.sha256(b).hexdigest())
    def geometry(self):
        mbr = self.read(0,512)
        partitions = []
        if mbr[510:512] == b'\x55\xaa':
            for i in range(4):
                e = mbr[446+i*16:462+i*16]
                start, count = u32(e,8),u32(e,12)
                if e[4] and start and count and start+count <= self.length//512:
                    partitions.append(dict(index=i,type=f'0x{e[4]:02x}',start_sector=start,sectors=count,bootable=e[0]==0x80))
        direct = self.parse_bpb(0,self.length//512)
        # Require a unique plausible FAT volume, rather than treating arbitrary
        # data in an MBR as a valid filesystem.
        candidates=[]
        if direct: candidates.append(('superfloppy',direct))
        for p in partitions:
            if p['type'] in ('0x01','0x04','0x06','0x0e','0x0b','0x0c'):
                g=self.parse_bpb(p['start_sector'],p['sectors'])
                if g: candidates.append(('partitioned',g))
        require(len(candidates)==1, 'no unique readable FAT volume (possibly unformatted)')
        self.layout,self.g=candidates[0]
        require('unsupported' not in self.g, self.g.get('unsupported',''))
        self.partitions=partitions
        self.kind=int(self.g['fat_type'][3:])
        g=self.g
        self.max_cluster=g['data_clusters']+1
        self.cbytes=g['sectors_per_cluster']*512
        fat_at=(g['start_sector']+g['reserved_sectors'])*512
        fat_size=g['fat_sectors']*512
        self.fat=self.read(fat_at,fat_size)
        self.fat_hashes=[hashlib.sha256(self.read(fat_at+i*fat_size,fat_size)).hexdigest()
                         for i in range(g['fat_count'])]
        self.root_at=fat_at+g['fat_count']*fat_size
        self.data_at=self.root_at+g['root_sectors']*512
        self.root_hash=hashlib.sha256(self.read(self.root_at,g['root_sectors']*512)).hexdigest()
    def next_cluster(self,c):
        if self.kind==16: return u16(self.fat,2*c)
        at=c+c//2
        v=u16(self.fat,at)
        return (v>>4 if c&1 else v)&0xfff
    def chain(self,start):
        seen=set(); c=start
        eoc=0xff8 if self.kind==12 else 0xfff8
        while c<eoc:
            require(2<=c<=self.max_cluster and c not in seen, 'invalid or cyclic FAT chain')
            seen.add(c)
            yield self.read(self.data_at+(c-2)*self.cbytes,self.cbytes)
            c=self.next_cluster(c)
    def directory(self,chunks,parent='',depth=0):
        require(depth<=64,'directory nesting too deep')
        lfn=[]
        for raw in chunks:
            for i in range(0,len(raw)-31,32):
                e=raw[i:i+32]
                if e[0]==0: return
                if e[0]==0xe5: lfn=[];continue
                if e[11]==0xf:
                    lfn.append(e);continue
                name=shortname(e)
                if lfn:
                    count=lfn[0][0]&31
                    if count and len(lfn)==count and lfn[0][0]&64 and all(
                        (v[0]&31)==count-j and v[13]==lfn_checksum(e) for j,v in enumerate(lfn)
                    ):
                        utf=b''.join(v[1:11]+v[14:26]+v[28:32] for v in reversed(lfn))
                        name=utf.decode('utf-16le','replace').split('\0')[0].rstrip('\uffff')
                    lfn=[]
                attr=e[11]
                if attr&8:
                    if not parent: self.volume_labels.append(e[:11].decode('cp437').rstrip())
                    continue
                if name in ('.','..'): continue
                c, size=u16(e,26),u32(e,28)
                path=parent+name
                row=dict(path=path,type='directory' if attr&16 else 'file',attributes=f'0x{attr:02x}',
                         first_cluster=c,size=size,created_date_raw=f'{u16(e,16):04x}',
                         created_time_raw=f'{u16(e,14):04x}',modified_date_raw=f'{u16(e,24):04x}',
                         modified_time_raw=f'{u16(e,22):04x}',accessed_date_raw=f'{u16(e,18):04x}')
                self.entries.append(row)
                require(len(self.entries)<=100000,'too many entries')
                if attr&16:
                    require(c not in self.dirs and c>=2,'cross-linked or invalid directory')
                    self.dirs.add(c);self.directory(self.chain(c),path+'/',depth+1)
                else:
                    left=size;h=hashlib.sha256()
                    if left:
                        for blob in self.chain(c):
                            part=blob[:left];h.update(part);left-=len(part)
                            if not left: break
                    require(left==0,'file shorter than recorded size')
                    row['sha256']=h.hexdigest()
    def report(self):
        self.geometry()
        self.directory([self.read(self.root_at,self.g['root_entries']*32)])
        return dict(image_bytes=self.length,layout=self.layout,partitions=self.partitions,
                    geometry=self.g,fat_copies_identical=len(set(self.fat_hashes))==1,
                    fat_sha256=self.fat_hashes,root_directory_sha256=self.root_hash,
                    volume_labels=self.volume_labels,entries=sorted(self.entries,key=lambda x:x['path'].casefold()))

def inspect(path):
    with open(path,'rb') as f:
        return Card(f,Path(path).stat().st_size).report()

def compare(a,b):
    x,y=inspect(a),inspect(b)
    gx,gy=x['geometry'],y['geometry']
    left={e['path']:e for e in x['entries']};right={e['path']:e for e in y['entries']}
    # Report metadata differences as well as directory/file names, but do not
    # declare different serials and timestamps a failure of emulation.
    common=sorted(left.keys()&right.keys())
    return dict(image_bytes=[x['image_bytes'],y['image_bytes']],layout=[x['layout'],y['layout']],
                volume_labels=[x['volume_labels'],y['volume_labels']],
                geometry_differences={k:[gx[k],gy[k]] for k in gx if gx[k]!=gy[k]},
                fat_copies_identical=[x['fat_copies_identical'],y['fat_copies_identical']],
                only_first=sorted(left.keys()-right.keys()),only_second=sorted(right.keys()-left.keys()),
                common_metadata_differences={p:{k:[left[p].get(k),right[p].get(k)] for k in left[p] if left[p].get(k)!=right[p].get(k)}
                                             for p in common if left[p]!=right[p]})

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image');parser.add_argument('compare_to',nargs='?')
    args=parser.parse_args()
    try: print(json.dumps(compare(args.image,args.compare_to) if args.compare_to else inspect(args.image),indent=2,ensure_ascii=True))
    except (OSError,InvalidCard,struct.error) as e: parser.exit(2,f'Card inspection: {e}\n')
