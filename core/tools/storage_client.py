"""Host side of the optional native ITERUM storage service protocol."""
from __future__ import annotations
import datetime as dt
import os
from pathlib import Path
import re
import struct
import re
import subprocess
import tempfile
import uuid
from debug_log import LOG,Follower
from dataclasses import dataclass

PAGE=4096
DATA=1088
CHUNK=PAGE-DATA
BASE=Path(__file__).resolve().parent.parent

def background_process_options():
    """Keep native console programs headless without changing their pipe protocol."""
    return {'creationflags': subprocess.CREATE_NO_WINDOW} if os.name == 'nt' else {}

class StorageError(RuntimeError):
    pass

def normalize(path):
    # Absolute guest drive paths only, not arbitrary host paths.
    path=path.replace('/','\\')
    if len(path)<3 or path[:3].upper() not in ('C:\\','E:\\'):
        raise StorageError("Only absolute C: and E: paths are supported")
    path=path[0].upper()+path[1:]
    parts=path[3:].rstrip('\\').split('\\') if path[3:] else []
    if any(not p or p in ('.','..') or any(ord(x)<32 or x in ':*?"<>|' for x in p) for p in parts):
        raise StorageError("Invalid guest file name")
    if len(path.encode('utf-16le'))>510: raise StorageError("Guest path is too long")
    return path[:3]+'\\'.join(parts)

def join(path,name):
    if not name or any(x in name for x in ('\\','/')):raise StorageError("Invalid name")
    return normalize(path.rstrip('\\')+'\\'+name)

def parent(path):
    path=normalize(path)
    if len(path)==3:return path
    return path.rsplit('\\',1)[0]+'\\' if path.count('\\')==1 else path.rsplit('\\',1)[0]

def name_of(path): return normalize(path).rstrip('\\').rsplit('\\',1)[-1]

@dataclass
class Entry:
    name:str
    attr:int
    size:int
    @property
    def directory(self):return bool(self.attr&16)

def executable():
    names=[BASE/'build-win/iterum.exe',BASE/'bin/iterum.exe'] if os.name=='nt' else [BASE/'build/iterum',BASE/'bin/iterum-linux-x86_64']
    exe=next((p for p in names if p.is_file()),None)
    if exe is None:raise StorageError("No compatible executable. See README build instructions.")
    return exe

def identify(board,mcu,ppm=None,exe=None):
    """What a firmware set is: dict with board, label, version, romcheck, detail."""
    args=[str(exe or executable()),'--identify',board,str(Path(mcu).resolve()),str(Path(ppm).resolve()) if ppm else '-']
    r=subprocess.run(args,capture_output=True,text=True,encoding='utf8',errors='replace',**background_process_options())
    if r.returncode:raise StorageError(r.stderr.strip() or 'Firmware could not be read')
    return dict(line.split('=',1) for line in r.stdout.splitlines() if '=' in line)

class CardIdentity:
    """Ask the core for a card's ID without starting a phone. Reads the card
    only. A search from nokia.dat can take minutes: follow it with progress,
    stop it with cancel()."""
    def __init__(self):self.proc=None;self.cancelled=False;self.progress=''
    def cancel(self):
        self.cancelled=True
        if self.proc and self.proc.poll() is None:self.proc.terminate()
    def read(self,board,mcu,ppm,card,settings=None):
        env={k:v for k,v in os.environ.items() if not k.startswith('ITERUM_')}
        card=Path(card).resolve();env.update(settings or {},ITERUM_FRESH='1',ITERUM_CARD=str(card),ITERUM_CARD_MODE='ro')
        with tempfile.TemporaryDirectory(prefix='iterum-id-') as d:
            if self.cancelled:raise StorageError('Cancelled.')
            self.proc=subprocess.Popen([str(executable()),board,str(Path(mcu).resolve()),str(Path(ppm).resolve()) if ppm else '-',str(Path(d)/'rom'),'0','bringup'],
                                       stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,text=True,encoding='utf8',errors='replace',env=env,**background_process_options())
            if self.cancelled:self.proc.terminate()
            line='';last=''
            for raw in self.proc.stderr:
                last=raw.strip() or last
                if raw.startswith('CARD ID: '):line=raw[9:].strip()
                m=re.match(r'MMC RECOVERY: (\d+)/(\d+)',raw)
                if m:self.progress=f'{100*int(m[1])//int(m[2])}% searched'
            code=self.proc.wait()
        if self.cancelled:
            # Our process held the card and could not put its lock away.
            try:Path(str(card)+'.iterum-card.lock').rmdir()
            except OSError:pass
            raise StorageError('Cancelled.')
        if code or not line:raise StorageError(last or 'The card could not be read.')
        return line

def card_id_of(line):
    """(ID as 32 hex digits, where it came from) from a CARD ID line."""
    text,_,cid=line.partition('; raw CID ')
    cid=re.sub('[^0-9a-fA-F]','',cid).upper()
    source=('entered by hand' if text.startswith('manual') else
            'ECP data'+(', confirmed by nokia.dat' if 'nokia.dat verified' in text else '') if 'automatic ECP' in text else
            'generic, not a game card ID' if 'synthetic CID' in text else 'nokia.dat')
    return cid,source

class CoreSession:
    """Own a single emulator subprocess and serialize all work in one thread."""
    def __init__(self,board,mcu,ppm,card=None,profile='default',sync=False,card_rw=True,exe=None,state_dir=None,options=None):
        self.board=board;self.card=Path(card).resolve() if card else None;self.card_rw=card_rw;self.card_settings={}
        self.ticks=self.booted=0 # phone time as the front end counts it, now and when the phone last started
        self.tmp=tempfile.TemporaryDirectory(prefix='iterum-')
        self.root=Path(self.tmp.name)
        self.log=(self.root/'emulator.log').open('w',encoding='utf8');self.follower=Follower(self.root/'emulator.log') if LOG.on else None
        if exe is None:exe=executable()
        env={k:v for k,v in os.environ.items() if k not in ('ITERUM_KEYS','ITERUM_SHOT_EVERY','ITERUM_FRESH','ITERUM_FLASH_STATE','ITERUM_CARD','ITERUM_CARD_MODE','ITERUM_CACHE_DATA')}
        env.update(ITERUM_CONTROL='1',ITERUM_STORAGE_BRIDGE='1',ITERUM_DEVICE_PROFILE=profile,ITERUM_SYNC_PC_CLOCK='1' if sync else '0')
        env.update(options or {}) # ITERUM_* settings chosen in the front end
        if LOG.on:env['ITERUM_TRACE_MMC']='1'
        if state_dir:env['ITERUM_STATE_DIR']=str(Path(state_dir).resolve())
        if card:env.update(ITERUM_CARD=str(Path(card).resolve()),ITERUM_CARD_MODE='rw' if card_rw else 'ro')
        args=[str(exe),board,str(Path(mcu).resolve()),str(Path(ppm).resolve()) if ppm else '-',str(self.root/'rom.dec'),'3500000000000000','bringup',str(self.root/'final.ppm'),'lcd','1','0','0']
        self.proc=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=self.log,text=True,encoding='utf8',errors='replace',bufsize=1,env=env,**background_process_options())
        said=self._wait('READY');self.thawed='THAW yes' in said # goes on from a phone frozen earlier
        for l in said:
            if l.startswith('THAW'):LOG.note('FASTBOOT '+('the kept phone was restored' if self.thawed else l[5:]))
    def trace(self,on):
        """The debug log has been turned on or off."""
        if on and not self.follower:self.follower=Follower(self.root/'emulator.log')
        self.command('trace mmc '+('on' if on else 'off'))
        if not on:self._unfollow()
    def _unfollow(self):
        if self.follower:self.follower.end();self.follower=None
    def _wait(self,expected='OK'):
        lines=[]
        while True:
            raw=self.proc.stdout.readline()
            if not raw:
                LOG.note(f'PHONE the core ended, code {self.proc.poll()}')
                raise StorageError(f"Emulator ended (code {self.proc.poll()}); see {self.root/'emulator.log'}")
            line=raw.rstrip('\r\n')
            if line.startswith(expected+' '):return lines
            if line.startswith(('ERROR ','STRICT STOP:','POWER OFF:','LIMIT')):
                LOG.note('PHONE '+line);raise StorageError(line)
            if line.startswith(('STORAGE ','CARDSTATUS ','STATS ','PREPARED ','THAW ')):lines.append(line)
    def card_line(self):
        """The core's account of the mounted card's ID, latest first."""
        try:lines=(self.root/'emulator.log').read_text(encoding='utf8',errors='replace').splitlines()
        except OSError:return ''
        return next((l[9:] for l in reversed(lines) if l.startswith('CARD ID: ')),'')
    def command(self,command):
        if '\n' in command or '\r' in command:raise StorageError('Invalid command')
        self.proc.stdin.write(command+'\n');self.proc.stdin.flush()
        return self._wait()
    def drop(self):
        """End it with nothing written: phone and card stay as they were last saved."""
        try:self.proc.communicate(input='drop\n',timeout=30)
        except (OSError,ValueError,subprocess.TimeoutExpired):self.proc.kill();self.proc.wait()
        self._unfollow();self.log.close();self.tmp.cleanup()
    def close(self):
        if self.proc.poll() is None:
            # Drain the final statistics while waiting for profile/card commits.
            self.proc.communicate(input='quit\n',timeout=30)
        else:self.proc.communicate()
        self._unfollow();self.log.close()
        self.tmp.cleanup()
        if self.proc.returncode:raise StorageError('Emulator exit failed; storage commit not confirmed')
    def shot(self):
        target=self.root/'screen.ppm'
        self.command('shot '+str(target));return target.read_bytes()
    def frames(self):
        """Frames the phone has drawn since it was started."""
        return self.counters()[1]
    def counters(self):
        """Phone time, frames, pixels, blocks read from and written to the card, idle phone time."""
        return tuple(int(x) for x in self.command('stats')[-1].split()[1:])
    def sound(self):
        """Samples since the last call: 48 kHz, 16-bit, mono."""
        target=self.root/'sound.pcm'
        self.command('sound '+str(target));return target.read_bytes()
    def view(self,mode,zoom,grid,tone):
        """The screen as displayed. shot() stays unfiltered: Browse compares its pixels."""
        target=self.root/'view.ppm'
        self.command(f'view {mode} {zoom} {grid} {tone} {target}');return target.read_bytes()
    def run(self,ticks):
        self.command('run '+str(ticks))
    def key(self,name):
        self.command('key '+name)
    def status(self):
        return self.command('storage status')==['STORAGE READY']

class StorageClient:
    def __init__(self,session):self.session=session
    def request(self,op,path=None,other=None,arg=0,data=b''):
        if len(data)>CHUNK:raise StorageError("Transfer chunk too large")
        packet=bytearray(PAGE-28)
        struct.pack_into('<IIII',packet,0,op,0,arg,len(data))
        for off,p in ((64,path),(576,other)):
            if p is not None:
                raw=normalize(p).encode('utf-16le')
                packet[off-28:off-28+len(raw)]=raw
        packet[DATA-28:DATA-28+len(data)]=data
        lines=self.session.command('storage '+packet.hex())
        if len(lines)!=1:raise StorageError('Missing storage reply')
        fields=lines[0].split(' ',3)
        if len(fields)==3:fields.append('')
        if len(fields)!=4:raise StorageError('Invalid reply')
        error,nextarg=int(fields[1]),int(fields[2])
        if error:raise StorageError(f"Symbian file service error {error} ({path or 'clock'})")
        return nextarg,bytes.fromhex(fields[3])
    def list(self,path):
        entries=[];idx=0
        while True:
            nxt,raw=self.request(1,path,arg=idx);pos=0
            while pos<len(raw):
                if len(raw)-pos<12:raise StorageError('Truncated directory response')
                att,size,n=struct.unpack_from('<III',raw,pos);pos+=12
                if n>255 or pos+n*2>len(raw):raise StorageError('Invalid directory response')
                name=raw[pos:pos+n*2].decode('utf-16le');pos+=n*2
                if name not in ('.','..'):entries.append(Entry(name,att,size))
            if nxt==0xffffffff:return entries
            if nxt<=idx:raise StorageError('Directory listing did not advance')
            idx=nxt
    def volume(self,path):
        _,raw=self.request(2,path);return struct.unpack('<QQ',raw)
    def mkdir(self,path):self.request(6,path)
    def remove_empty(self,path):self.request(7,path)
    def rename(self,src,dst):self.request(8,src,dst)
    def read(self,path):
        off=0
        while True:
            _,value=self.request(3,path,arg=off)
            if not value:break
            yield value;off+=len(value)
            if len(value)<CHUNK:break
    def upload_chunks(self,dst,chunks):
        dst=normalize(dst);folder=parent(dst)
        # Never replace an existing destination. Write a unique temporary file
        # first, then rename through RFs after all chunks have succeeded.
        tmp=join(folder,'IT'+uuid.uuid4().hex[:8].upper()+'.TMP')
        self.request(4,tmp)
        try:
            off=0
            for block in chunks:
                if not block:continue
                self.request(5,tmp,arg=off,data=block);off+=len(block)
            self.rename(tmp,dst)
        except Exception:
            try:self.remove_empty(tmp)
            except Exception:pass
            raise
    def upload(self,src,dst):
        src=Path(src)
        if src.is_symlink():raise StorageError('Symbolic links cannot be imported')
        if src.is_dir():
            self.mkdir(dst)
            for p in sorted(src.iterdir()):self.upload(p,join(dst,p.name))
            return
        if not src.is_file():raise StorageError("Not a regular file")
        with src.open('rb') as f:self.upload_chunks(dst,iter(lambda:f.read(CHUNK),b''))
    def download(self,src,dst,entry=None):
        dst=Path(dst)
        if dst.exists() or dst.is_symlink():raise StorageError(f"Destination exists: {dst}")
        if entry and entry.directory:
            dst.mkdir()
            for e in self.list(src):
                if Path(e.name).name!=e.name or e.name in ('.','..') or any(c in e.name for c in ('/','\\',':')):raise StorageError('Invalid guest name')
                self.download(join(src,e.name),dst/e.name,e)
            return
        # Exclusive output and remove incomplete transfer on failure.
        created=False
        try:
            with dst.open('xb') as f:
                created=True
                for block in self.read(src):f.write(block)
        except Exception:
            # Only remove a file that we created; an existing destination is never overwritten.
            if created:dst.unlink(missing_ok=True)
            raise
    def copy(self,src,dst,entry):
        src,dst=normalize(src),normalize(dst)
        if dst.casefold()==src.casefold() or dst.casefold().startswith(src.casefold()+'\\'):
            raise StorageError('Cannot copy a folder into itself')
        if entry.directory:
            self.mkdir(dst)
            for e in self.list(src):self.copy(join(src,e.name),join(dst,e.name),e)
        else:self.upload_chunks(dst,self.read(src))
    def delete(self,src,entry):
        src=normalize(src)
        if len(src)==3:raise StorageError('Cannot delete a drive')
        if entry.directory:
            for e in self.list(src):self.delete(join(src,e.name),e)
        self.remove_empty(src)
    def move(self,src,dst,entry):
        if normalize(src)[0]==normalize(dst)[0]:
            self.rename(src,dst)
        else:
            self.copy(src,dst,entry)
            self.delete(src,entry)
    def clock(self,value=None):
        if value is None:_,r=self.request(10)
        else:_,r=self.request(10,arg=1,data=struct.pack('<6I',value.year,value.month,value.day,value.hour,value.minute,value.second))
        return dt.datetime(*struct.unpack('<6I',r))
