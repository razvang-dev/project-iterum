"""An optional record for compatibility research: what the memory card is asked, what
the core says about the phone and its firmware, and how fast all of it is. Off unless
its user turns it on."""
import datetime,os,re,threading,time
from pathlib import Path

LIMIT=8<<20 # of each of the two files

def tagged(line):
    """'MMC CMD0 ...' and 'GUEST: ...' become '[MMC] CMD0 ...' and '[GUEST] ...'."""
    m=re.match(r'([A-Z]{2,})(?:: ?| )(.*)',line);return f'[{m[1]}] {m[2]}' if m else '[CORE] '+line

class DebugLog:
    def __init__(self):self.path=None;self.on=False;self.lock=threading.Lock()
    def place(self,folder):self.path=Path(folder)/'debug.txt'
    @property
    def older(self):return self.path.with_name('debug.old.txt')
    def set(self,on):self.on=bool(on and self.path)
    def note(self,text):
        if not self.on:return
        at=datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S')
        self.write(''.join(f'{at} {tagged(l)}\n' for l in text.splitlines() if l))
    def write(self,text):
        with self.lock:
            try:
                self.path.parent.mkdir(parents=True,exist_ok=True)
                with self.path.open('a',encoding='utf8') as f:f.write(text);size=f.tell()
                if size>LIMIT:os.replace(self.path,self.older)
            except OSError:pass # a full disk does not stop the phone
    def size(self):return sum(p.stat().st_size for p in (self.older,self.path) if p.exists()) if self.path else 0
    def clear(self):
        with self.lock:
            for p in (self.older,self.path):p.unlink(missing_ok=True)
    def save(self,target):
        with self.lock,open(target,'wb') as out:
            for p in (self.older,self.path):
                if p.exists():out.write(p.read_bytes())

LOG=DebugLog()

class Follower:
    """Takes over what a running core adds to its own log file."""
    def __init__(self,path):
        self.file=open(path,'rb');self.file.seek(0,2);self.rest=b'';self.ended=threading.Event()
        self.thread=threading.Thread(target=self.run,daemon=True);self.thread.start()
    def take(self):
        lines=(self.rest+self.file.read()).split(b'\n');self.rest=lines.pop()
        if lines:LOG.note(re.sub(r'(IMEI )\d+',r'\1(left out)',b'\n'.join(lines).decode('utf8','replace')))
    def run(self):
        while not self.ended.wait(.1):self.take()
        self.take();self.file.close()
    def end(self):self.ended.set();self.thread.join(5)

def between(a,b,seconds):
    """What happened between two readings of the core's counters."""
    ticks=max(1,b[0]-a[0]);seconds=max(.001,seconds)
    text=f'{ticks/104e6:.1f} s of phone time in {seconds:.1f} s, speed {ticks/1.04e6/seconds:.0f}%, {(b[1]-a[1])/seconds:.1f} FPS'
    if len(a)>5 and len(b)>5:text+=f', phone CPU {100-(b[5]-a[5])*100/ticks:.0f}% busy, card read {(b[3]-a[3])//2} KB, written {(b[4]-a[4])//2} KB'
    return text

class Performance:
    """A line about every five seconds of a running phone."""
    def __init__(self):self.forget()
    def forget(self):self.mark=None;self.spans=[]
    def slice(self,seconds):self.spans.append(seconds)
    def reading(self,counters):
        now=time.monotonic()
        if self.mark and now-self.mark[0]<5:return
        if self.mark and self.spans:
            ms=[1000*x for x in self.spans]
            LOG.note(f'PERF {between(self.mark[1],counters,now-self.mark[0])}, a slice takes {sum(ms)/len(ms):.1f} ms, longest {max(ms):.1f} ms')
        self.mark=now,counters;self.spans=[]
