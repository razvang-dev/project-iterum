"""Plays the phone's sound: 48 kHz, 16-bit, mono. Standard library only.
Windows uses waveOut; elsewhere a player program that is already installed."""
import array
import collections
import os
import shutil
import subprocess
import sys
import threading
import time
from speaker_filter import SpeakerFilter

RATE=48000
BLOCK=480 # 10 ms

class PipeDevice:
    """A command line player. Its pipe is kept short, so that waiting for room
    in it keeps time and adds little delay."""
    COMMANDS=(('pacat',['--playback','--raw','--format=s16le',f'--rate={RATE}','--channels=1','--latency-msec=40','--client-name=ITERUM']),
              ('pw-cat',['--playback','--format','s16',f'--rate={RATE}','--channels','1','--latency','40ms','-']),
              ('aplay',['-q','-t','raw','-f','S16_LE','-r',str(RATE),'-c','1','--buffer-time=50000','-']),
              ('play',['-q','-t','raw','-e','signed','-b','16','-r',str(RATE),'-c','1','-']))
    def __init__(self):
        for name,args in self.COMMANDS:
            if not shutil.which(name):continue
            self.proc=subprocess.Popen([name,*args],stdin=subprocess.PIPE,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,bufsize=0)
            try:
                import fcntl
                fcntl.fcntl(self.proc.stdin.fileno(),getattr(fcntl,'F_SETPIPE_SZ',1031),4096)
            except (ImportError,OSError):pass
            time.sleep(.2) # a player without a sound card gives up at once
            if self.proc.poll() is None:self.name=name;return
        raise OSError('No sound player works here. Install pulseaudio-utils, pipewire or alsa-utils.')
    def write(self,data):
        view=memoryview(data)
        try:
            while view:view=view[self.proc.stdin.write(view):]
        except OSError:raise OSError('The sound player stopped.')
    def close(self):
        self.proc.kill();self.proc.wait()
        try:self.proc.stdin.close()
        except OSError:pass

class WaveOutDevice:
    name='waveOut';BUFFERS=5
    def __init__(self):
        import ctypes
        from ctypes import wintypes as w
        self.c=ctypes;self.dll=ctypes.WinDLL('winmm')
        class Format(ctypes.Structure):
            _fields_=[('tag',w.WORD),('channels',w.WORD),('rate',w.DWORD),('bytes',w.DWORD),('align',w.WORD),('bits',w.WORD),('extra',w.WORD)]
        class Header(ctypes.Structure):
            _fields_=[('data',ctypes.c_void_p),('length',w.DWORD),('recorded',w.DWORD),('user',ctypes.c_size_t),('flags',w.DWORD),('loops',w.DWORD),('next',ctypes.c_void_p),('reserved',ctypes.c_size_t)]
        self.size=ctypes.sizeof(Header);self.handle=ctypes.c_void_p()
        self.dll.waveOutOpen.argtypes=[ctypes.POINTER(ctypes.c_void_p),w.UINT,ctypes.POINTER(Format),ctypes.c_size_t,ctypes.c_size_t,w.DWORD]
        for call in ('waveOutPrepareHeader','waveOutWrite','waveOutUnprepareHeader'):getattr(self.dll,call).argtypes=[ctypes.c_void_p,ctypes.POINTER(Header),w.UINT]
        for call in ('waveOutReset','waveOutClose'):getattr(self.dll,call).argtypes=[ctypes.c_void_p]
        form=Format(1,1,RATE,RATE*2,2,16,0)
        if self.dll.waveOutOpen(ctypes.byref(self.handle),0xffffffff,ctypes.byref(form),0,0,0):raise OSError('No sound output device is available.')
        self.buffers=[]
        for _ in range(self.BUFFERS):
            memory=ctypes.create_string_buffer(BLOCK*2);h=Header(data=ctypes.addressof(memory),length=BLOCK*2)
            if self.dll.waveOutPrepareHeader(self.handle,ctypes.byref(h),self.size):raise OSError('The sound output could not be prepared.')
            h.flags|=1;self.buffers.append((h,memory)) # 1: finished, so free to use
        self.at=0
    def write(self,data):
        h,memory=self.buffers[self.at];limit=time.monotonic()+1
        while not h.flags&1:
            if time.monotonic()>limit:raise OSError('The sound output stopped.')
            time.sleep(.001)
        self.c.memmove(memory,data,len(data));h.length=len(data);h.flags&=~1
        if self.dll.waveOutWrite(self.handle,self.c.byref(h),self.size):h.flags|=1;raise OSError('The sound output stopped.')
        self.at=(self.at+1)%self.BUFFERS
    def close(self):
        self.dll.waveOutReset(self.handle)
        for h,_ in self.buffers:self.dll.waveOutUnprepareHeader(self.handle,self.c.byref(h),self.size)
        self.dll.waveOutClose(self.handle)

def open_device():return WaveOutDevice() if os.name=='nt' else PipeDevice()

class Player:
    """Keeps a device supplied from its own thread. When the phone runs slower
    than real time the sound pauses to collect a little again, rather than
    crackling; when it gets ahead the oldest part is dropped."""
    START=BLOCK*8;LIMIT=BLOCK*30
    def __init__(self,device=None,authentic=True):
        self.speaker=SpeakerFilter();self.authentic=authentic
        self.device=device or open_device();self.queue=collections.deque();self.size=0;self.volume=100
        self.lock=threading.Lock();self.running=True;self.playing=False;self.error=None;self.pauses=0;self.last=0
        self.thread=threading.Thread(target=self.work,daemon=True);self.thread.start()
    def add(self,data):
        """Samples as little-endian bytes."""
        samples=array.array('h');samples.frombytes(data[:len(data)&~1])
        if sys.byteorder=='big':samples.byteswap()
        with self.lock:
            self.queue.extend(samples)
            if len(self.queue)>self.LIMIT:
                for _ in range(len(self.queue)-self.START):self.queue.popleft()
    def clear(self):
        with self.lock:self.queue.clear()
    def block(self):
        with self.lock:
            if not self.playing and len(self.queue)>=self.START:self.playing=True
            if not self.playing:return array.array('h',bytes(BLOCK*2))
            n=min(BLOCK,len(self.queue));out=array.array('h',(self.queue.popleft() for _ in range(n)))
        if self.volume!=100:
            v=self.volume;out=array.array('h',(x*v//100 for x in out))
        if n:self.last=out[-1]
        if n<BLOCK: # ran dry: glide to silence and collect again
            self.playing=False;self.pauses+=1;k=BLOCK-n;out.extend(self.last*(k-1-i)//k for i in range(k))
        return out
    def work(self):
        try:
            while self.running:
                out=self.speaker.apply(self.block(),self.authentic)
                if sys.byteorder=='big':out.byteswap()
                self.device.write(out.tobytes())
        except (OSError,ValueError) as e:
            if self.running:self.error=str(e) or 'The sound output stopped.'
        finally:self.device.close()
    def close(self):self.running=False;self.thread.join(2)
