"""Transactional host-side FAT12/16 image editing, only while unmounted.
Preserves the original boot sector, volume identity, layout and unrelated
files. All mutations run on an independent sibling copy, verified before
atomic replacement. Never touch the CID sidecar.
"""
from pathlib import Path
from dataclasses import dataclass
import datetime
import os
import shutil
import struct
import tempfile
from inspect_card import Card, InvalidCard, require, u16, u32, shortname, lfn_checksum
from make_card import entries, dirent
from storage_client import normalize,join,parent,Entry,StorageError

@dataclass
class Node:
    name:str
    attr:int
    cluster:int
    size:int
    offsets:list
    raw:bytes
    @property
    def directory(self):return bool(self.attr&16)

class FATVolume(Card):
    def __init__(self,f,length):
        super().__init__(f,length);self.geometry()
        require(len(set(self.fat_hashes))==1,'FAT copies differ; refusing to modify this image')
        self.fat=bytearray(self.fat)
        self.eoc=0xfff if self.kind==12 else 0xffff
        self.fat_at=(self.g['start_sector']+self.g['reserved_sectors'])*512
        self.validate()
    def write(self,at,data):
        require(0<=at<=self.length and len(data)<=self.length-at,'write outside volume')
        self.f.seek(at);self.f.write(data)
    def setfat(self,c,v):
        require(2<=c<=self.max_cluster,'invalid cluster')
        if self.kind==16:struct.pack_into('<H',self.fat,c*2,v)
        else:
            at=c+c//2;n=u16(self.fat,at)
            n=(n&0xf)|(v<<4) if c&1 else (n&0xf000)|v
            struct.pack_into('<H',self.fat,at,n)
    def chain_ids(self,c):
        seen=set();end=0xff8 if self.kind==12 else 0xfff8
        while c<end:
            require(2<=c<=self.max_cluster and c not in seen,'corrupt cluster chain')
            seen.add(c);yield c;c=self.next_cluster(c)
    def at(self,c):return self.data_at+(c-2)*self.cbytes
    def slots(self,c):
        if not c:return list(range(self.root_at,self.root_at+self.g['root_entries']*32,32))
        return [p for n in self.chain_ids(c) for p in range(self.at(n),self.at(n)+self.cbytes,32)]
    def nodes(self,c):
        lfn=[]
        for off in self.slots(c):
            e=self.read(off,32)
            if not e[0]:break
            if e[0]==0xe5:lfn=[];continue
            if e[11]==15:lfn.append((off,e));continue
            name=shortname(e);offs=[off]
            if lfn:
                n=lfn[0][1][0]&31
                if n==len(lfn) and lfn[0][1][0]&64 and all((v[0]&31)==n-j and v[13]==lfn_checksum(e) for j,(_,v) in enumerate(lfn)):
                    raw=b''.join(v[1:11]+v[14:26]+v[28:32] for _,v in reversed(lfn))
                    name=raw.decode('utf-16le','strict').split('\0')[0].rstrip('\uffff')
                    offs=[a for a,_ in lfn]+offs
                else:raise InvalidCard('malformed long-name entries; refusing to modify')
                lfn=[]
            yield Node(name,e[11],u16(e,26),u32(e,28),offs,e)
    def resolve(self,path):
        path=normalize(path)
        if path[0]!='E':raise StorageError('Offline editor supports E: only')
        if len(path)==3:return Node('',16,0,0,[],b'')
        c=0
        for ix,p in enumerate(path[3:].split('\\')):
            found=[n for n in self.nodes(c) if not n.attr&8 and n.name.casefold()==p.casefold()]
            if len(found)!=1:raise StorageError('Path not found: '+path)
            node=found[0]
            if ix<len(path[3:].split('\\'))-1 and not node.directory:raise StorageError('Not a directory')
            c=node.cluster
        return node
    def validate(self):
        owned=set()
        def visit(c,depth):
            require(depth<=64,'directory depth exceeds limit')
            if c:
                ids=set(self.chain_ids(c));require(not owned&ids,'cross-linked directory');owned.update(ids)
            names=set()
            for n in self.nodes(c):
                if n.attr&8 or n.name in ('.','..'):continue
                require(n.name.casefold() not in names,'duplicate case-insensitive directory name')
                names.add(n.name.casefold())
                if n.directory:require(n.cluster>=2,'invalid directory cluster');visit(n.cluster,depth+1)
                elif n.cluster:
                    clusters=set(self.chain_ids(n.cluster));require(not owned&clusters,'cross-linked file');owned.update(clusters)
                    require(len(clusters)*self.cbytes>=n.size,'truncated cluster chain')
                else:require(n.size==0,'file missing clusters')
        visit(0,0)
    def allocate(self,count):
        if count==0:return []
        found=[]
        for c in range(2,self.max_cluster+1):
            if self.next_cluster(c)==0:found.append(c)
            if len(found)==count:break
        if len(found)!=count:raise StorageError('MMC is full')
        for i,c in enumerate(found):
            self.setfat(c,found[i+1] if i+1<len(found) else self.eoc)
            self.write(self.at(c),bytes(self.cbytes))
        return found
    def free(self,c):
        if c:
            for n in list(self.chain_ids(c)):self.setfat(n,0)
    def add(self,folder,name,attr,cluster,size,old=None):
        require(name not in ('','.','..') and not name.endswith((' ','.')),'invalid FAT filename')
        join('E:\\',name) # enforce path/character checks
        if len(name.encode('utf-16le'))>510:raise StorageError('Filename too long')
        nodes=list(self.nodes(folder))
        if any(n.name.casefold()==name.casefold() for n in nodes):raise StorageError('Destination already exists: '+name)
        used={n.raw[:11].decode('cp437') for n in nodes}
        blob=bytearray(entries(name,attr,cluster,size,used))
        if old:
            # Preserve all existing short-entry timestamps and attributes.
            blob[-32+11:-32+26]=old[11:26]
        else:
            now=datetime.datetime.now();date=(min(max(now.year,1980),2107)-1980)*512+now.month*32+now.day
            time=now.hour*2048+now.minute*32+now.second//2
            struct.pack_into('<HHH',blob,len(blob)-18,time,date,date)
            struct.pack_into('<HH',blob,len(blob)-10,time,date)
        needed=len(blob)//32
        slots=self.slots(folder);run=[];end=False
        for off in slots:
            b=self.read(off,1)[0];end=end or b==0
            if b==0xe5 or end:run.append(off)
            else:run=[]
            if len(run)==needed:break
        while len(run)<needed:
            if not folder:raise StorageError('MMC root directory is full')
            last=list(self.chain_ids(folder))[-1];new=self.allocate(1)[0];self.setfat(last,new)
            extra=list(range(self.at(new),self.at(new)+self.cbytes,32))
            run.extend(extra[:needed-len(run)])
        # If the new entries consume the original end, keep a following terminator.
        was_end=any(self.read(o,1)==b'\0' for o in run)
        for i,off in enumerate(run):self.write(off,blob[i*32:(i+1)*32])
        allslots=self.slots(folder)
        if was_end:
            ix=allslots.index(run[-1])+1
            if ix<len(allslots):self.write(allslots[ix],bytes(32))
    def mkdir(self,path):
        path=normalize(path);p=self.resolve(parent(path))
        if not p.directory:raise StorageError('Parent is not a directory')
        c=self.allocate(1)[0]
        self.write(self.at(c),dirent(b'.          ',16,c,0)+dirent(b'..         ',16,p.cluster,0))
        self.add(p.cluster,path.rsplit('\\',1)[-1],16,c,0)
    def write_file(self,src,dst):
        p=self.resolve(parent(dst));size=src.stat().st_size
        if not p.directory:raise StorageError('Parent is not a directory')
        if size>0xffffffff:raise StorageError('File exceeds FAT size limit')
        chunks=self.allocate((size+self.cbytes-1)//self.cbytes)
        with src.open('rb') as f:
            for c in chunks:self.write(self.at(c),f.read(self.cbytes))
        self.add(p.cluster,dst.rsplit('\\',1)[-1],32,chunks[0] if chunks else 0,size)
    def import_path(self,src,dst):
        if src.is_symlink():raise StorageError('Symbolic links cannot be imported')
        if src.is_dir():
            self.mkdir(dst)
            for p in sorted(src.iterdir()):self.import_path(p,join(dst,p.name))
        elif src.is_file():self.write_file(src,dst)
        else:raise StorageError('Not a regular file or folder')
    def export(self,path,dst):
        n=self.resolve(path)
        if n.directory:
            dst.mkdir()
            for child in self.nodes(n.cluster):
                if not child.attr&8 and child.name not in ('.','..'):
                    join('E:\\',child.name);self.export(join(path,child.name),dst/child.name)
        else:
            with dst.open('xb') as f:
                left=n.size
                if left:
                    for c in self.chain_ids(n.cluster):
                        data=self.read(self.at(c),min(self.cbytes,left));f.write(data);left-=len(data)
                        if not left:break
                    require(left==0,'truncated file')
    def delete(self,path):
        n=self.resolve(path)
        if not n.offsets:raise StorageError('Cannot delete drive root')
        if n.attr&1:raise StorageError('Read-only entry')
        if n.directory:
            for child in list(self.nodes(n.cluster)):
                if not child.attr&8 and child.name not in ('.','..'):self.delete(join(path,child.name))
        self.free(n.cluster)
        for off in n.offsets:self.write(off,b'\xe5')
    def rename(self,src,dst):
        n=self.resolve(src);p=self.resolve(parent(dst));oldp=self.resolve(parent(src))
        if not n.offsets or not p.directory:raise StorageError('Invalid move')
        if n.attr&1:raise StorageError('Read-only entry')
        if dst.casefold().startswith(src.casefold()+'\\'):raise StorageError('Cannot move folder into itself')
        self.add(p.cluster,dst.rsplit('\\',1)[-1],n.attr,n.cluster,n.size,n.raw)
        if n.directory and p.cluster!=oldp.cluster:
            self.write(self.at(n.cluster)+32+26,struct.pack('<H',p.cluster))
        for off in n.offsets:self.write(off,b'\xe5')
    def flush(self):
        for i in range(self.g['fat_count']):self.write(self.fat_at+i*len(self.fat),self.fat)
        self.f.flush();os.fsync(self.f.fileno())

class MMCClient:
    def __init__(self,image,readonly=False):self.image=Path(image).resolve();self.readonly=readonly
    def read(self,fn):
        lock=Path(str(self.image)+'.iterum-card.lock')
        try:lock.mkdir()
        except FileExistsError:raise StorageError('MMC is mounted or already being edited')
        try:
            with self.image.open('rb') as f:return fn(FATVolume(f,self.image.stat().st_size))
        finally:lock.rmdir()
    def mutate(self,fn):
        if self.readonly:raise StorageError('MMC selected as read-only')
        lock=Path(str(self.image)+'.iterum-card.lock')
        try:lock.mkdir()
        except FileExistsError:raise StorageError('MMC is already being edited')
        tmp=None
        try:
            original=self.image.stat()
            with tempfile.NamedTemporaryFile(prefix='.iterum-',suffix='.img',dir=self.image.parent,delete=False) as out:tmp=Path(out.name)
            shutil.copy2(self.image,tmp)
            with tmp.open('r+b') as f:
                v=FATVolume(f,original.st_size);result=fn(v);v.flush()
            with tmp.open('rb') as f:FATVolume(f,original.st_size)
            now=self.image.stat()
            if (now.st_mtime_ns,now.st_size,now.st_ino)!=(original.st_mtime_ns,original.st_size,original.st_ino):raise StorageError('MMC changed during edit; original retained')
            os.replace(tmp,self.image);tmp=None
            return result
        finally:
            if tmp:tmp.unlink(missing_ok=True)
            lock.rmdir()
    def list(self,path):
        def op(v):
            n=v.resolve(path)
            if not n.directory:raise StorageError('Not a directory')
            return [Entry(x.name,x.attr,x.size) for x in v.nodes(n.cluster) if not x.attr&8 and x.name not in ('.','..')]
        return self.read(op)
    def volume(self,path):
        return self.read(lambda v:(v.g['data_clusters']*v.cbytes,sum(v.next_cluster(c)==0 for c in range(2,v.max_cluster+1))*v.cbytes))
    def upload(self,src,dst):self.mutate(lambda v:v.import_path(Path(src),dst))
    def download(self,src,dst,entry=None):self.read(lambda v:v.export(src,Path(dst)))
    def mkdir(self,path):self.mutate(lambda v:v.mkdir(path))
    def delete(self,path,entry=None):self.mutate(lambda v:v.delete(path))
    def rename(self,src,dst):self.mutate(lambda v:v.rename(src,dst))
