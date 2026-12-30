"""The phone behind Game Mode: an N-Gage QD that is frozen at its home screen
and goes on from there for every game (FastBoot). Nokia's own screens are told
by fingerprints of parts of them, see qd_swap. All of it runs on the thread of
the core; stop and hurry may be set from any other."""
import hashlib
from pathlib import Path
import re
import shutil
import threading
import time
from debug_log import LOG,between
from qd_swap import SECOND,release,status
from storage_client import StorageError

BOARD='rh29';VERSION='V04.10' # whose screens are known
ANTENNA=(0,29,11,14);PLAIN='ce5660ad4f8a0794c7444cc05e9ce2d037bfe42638b0116ac9edc436cc8a11f1';FADED='2cd2c8fd33fad228f193262ed2ad02742039af0f33ab0366218484f53b894722' # faded: behind a note
WALLPAPER=(16,112,80,20,'664a5d287f5deb63b5eae5f0a114293141d00203dfbb5735181c58d7028bcfdc')
BATTERY=(165,31,10,12,'457ecb4fecd625b3804cac30568a5284815680efceb296041f22e033b56c2b51')
TITLE=(70,30,90,8);BAR='4fb7bb078d5c9c0e9f3e2f270200e115b2c233186200213a335fd575b0abdb78';GREY='0dc9604813380fb44b32565adaac6226b3944f1699bc126a7c5dea8c39e157b4' # the pattern beside an application's title
ICONS=(8,50,48,20,'2b1a39445db5d7f81077fb2e533f0281fb8a9da468ce674d8e52033e0f6f8f11') # the first one in the main menu
MENU=(57,4,34,18,'c6593c7cc1056f397f9e71b7d02ae1d0896ef89fe93ed1b9b9d6c821211602d6') # its title
NOTE=(7,96,98,64,'ac1df241bad7e663f0197f44793663d0aa5203421d5334d2b35c9ea25421fe3a') # "Applications on memory card can be opened from 'Menu'"
INSERTED=(7,96,100,60,'b0e84c2d1b3158f6525d9dd8dee0804fbd792a32b23d5cfe54a1470ef8a88d73') # a writable card has come in
NAMES=('up','down','left','right','select','lsk','rsk','clear','edit','send','end','menu','star','hash',*'0123456789')

class Look:
    """What is on the phone's screen."""
    def __init__(self,ppm):
        self.raw=ppm.split(b'\n',3)[3]
        if len(self.raw)!=176*208*3:raise StorageError('Unexpected screen size')
        self.known={}
    def part(self,x,y,w,h):return b''.join(self.raw[(r*176+x)*3:(r*176+x+w)*3] for r in range(y,y+h))
    def sees(self,mark):
        x,y,w,h,print_=mark;at=x,y,w,h
        if at not in self.known:self.known[at]=hashlib.sha256(self.part(*at)).hexdigest()
        return self.known[at]==print_
    def flat(self,x,y,w,h):p=self.part(x,y,w,h);return p==p[:3]*(w*h)
    @property
    def plain(self):return self.sees((*ANTENNA,PLAIN))
    @property
    def faded(self):return self.sees((*ANTENNA,FADED))
    @property
    def nokia(self):return self.plain or self.faded
    @property
    def wallpaper(self):return self.sees(WALLPAPER)
    @property
    def icons(self):return self.sees(ICONS)
    @property
    def barred(self):return self.sees((*TITLE,BAR)) or self.sees((*TITLE,GREY))
    @property
    def outside(self):
        """The phone's own home screen or main menu, and no longer something from the
        card. An application can keep Nokia's title bar, as a home-made one may do;
        those two are known by more than that."""
        return self.wallpaper or self.sees(BATTERY) or self.icons or self.sees(MENU) or self.nokia and not self.barred
    @property
    def empty(self):return self.flat(0,48,176,138) # an application with a title bar that has nothing below it yet
    @property
    def blank(self):return self.flat(0,0,176,208)

class GamePhone:
    def __init__(self,start,frozen,settings):
        """start(settings): a new core with these ITERUM_* settings. frozen: where the phone waits."""
        self.start=start;self.frozen=Path(frozen);self.settings=settings;self.session=None
        self.stop=threading.Event()  # give up the game that is loading
        self.hurry=threading.Event() # someone wants the phone: no time to renew it
        self.stale=False             # started with settings that are no longer wanted
        self.ending=self.titled=0;self.seen=None
    # The phone, out of sight
    def look(self):self.seen=Look(self.session.shot());return self.seen
    def run(self,seconds,look=True):
        ticks=int(seconds*SECOND);self.session.run(ticks);self.session.ticks+=ticks
        return self.look() if look else None
    def key(self,name,after):
        self.session.command('hold '+name);self.run(.06,False);self.session.command('release '+name);return self.run(after)
    def wait(self,what,seconds):
        look=self.look()
        for _ in range(int(seconds*4)):
            if what(look):return True
            look=self.run(.25)
        return what(look)
    def home(self,seconds,given_up=lambda:False):
        """Until its home screen has been there for a while."""
        still=over=0
        for i in range(int(seconds*4)):
            if given_up():return False
            look=self.run(.25);still=still+1 if look.plain and not look.barred else 0
            if still>=4:return True
            over=0 if look.nokia else over+1
            if look.faded and i%16==15 or over>=24 and i%12==11:self.key('lsk',0) # a note, or the questions of a first start
        return False
    def keep(self):
        self.frozen.parent.mkdir(parents=True,exist_ok=True)
        try:self.session.command('freeze '+str(self.frozen))
        except StorageError:
            if self.session.proc.poll() is not None:raise # else only the next start takes longer
    def up(self):
        """Gets the phone ready: at once from its frozen self, or by starting it."""
        settings=dict(self.settings)
        if self.frozen.is_file():settings['ITERUM_THAW']=str(self.frozen)
        self.session=self.start(settings);self.stale=False
        if not self.session.thawed:self.settle()
    def settle(self,given_up=lambda:False,again=True):
        for _ in range(50):
            if given_up():return False
            self.run(.5,False)
        for _ in range(10):
            if not self.home(400,given_up):return False # a phone that is new formats its memory first
            before=self.key('end',2)
            # Nokia's own background is the last thing to be drawn. With another one it is when nothing moves any more.
            if before.outside and before.wallpaper:break
            for _ in range(24):
                if given_up():return False
                now=self.run(.25)
            if now.outside and now.plain and now.part(0,66,176,142)==before.part(0,66,176,142):break
        # After the very first start, with its questions for time and date, the clock
        # cannot be moved while the phone runs. It can after another one.
        try:self.session.command('clock')
        except StorageError:
            if self.session.proc.poll() is not None:raise
            if again:self.session.command('restart sync');return self.settle(given_up,False)
        self.key('end',1);self.keep();return True
    def back(self):
        """Forgets all that happened since the phone was last kept. A game that is cut
        short while it loads can leave Nokia's sound server broken for the next ones."""
        if self.session:self.session.drop();self.session=None
        self.up()
    def renew(self):
        """Switches the phone off and on, so that the next game finds nothing left of
        the last. If somebody is quicker, the phone as it was before does."""
        if self.hurry.is_set() and not self.stale:return
        if self.stale:self.session.close();self.session=None;self.up();return
        self.session.command('restart sync')
        if not self.settle(self.hurry.is_set):self.back()
    # Games
    def begin(self,card,writable,prepare):
        """Card in, and its game opened. None once it is to be seen, '' when it was
        given up, else why it did not start."""
        if not LOG.on:return self._begin(card,writable,prepare)
        LOG.note(f"CARD {Path(card).name}, {'R/W' if writable else 'R/O'}");before=self.session.counters();since=time.monotonic()
        problem=self._begin(card,writable,prepare)
        LOG.note('GAME '+('to be seen' if problem is None else 'not started: '+problem if problem else 'given up while it loaded')+', '+between(before,self.session.counters(),time.monotonic()-since));return problem
    def _begin(self,card,writable,prepare):
        s=self.session;self.ending=0
        if self.stop.is_set():return ''
        if prepare:
            s.command('card prepare '+str(card))
            while s.command('card prepared')[-1].split()[1]=='busy':
                if self.stop.is_set():return ''
                time.sleep(.05)
        try:s.command('clock')
        except StorageError:
            if s.proc.poll() is not None:raise
            s.command('restart sync') # this PC's clock was set back
            if not self.settle(self.stop.is_set):return ''
        self.key('end',.5) # a clock that jumps brings up the screen saver
        for name,value in (('MODE','rw' if writable else 'ro'),('AUTO_ID','1'),('CID_ENABLED','0'),('RECOVERY','0')):s.command(f'card set ITERUM_CARD_{name} {value}')
        try:s.command('card open '+str(card))
        except StorageError as e:
            if s.proc.poll() is not None:raise
            return re.sub('^ERROR ','',str(e))
        since=s.ticks;opened=False;seen=titled=0
        while not self.stop.is_set():
            look=self.run(.25);out=look.outside;bar=not out and look.barred
            titled=titled+1 if bar and look.plain and not look.empty else 0
            seen=0 if out or bar or look.nokia else seen+(not look.blank)
            if titled>=2 or seen>=2:
                self.titled=1000 if bar else -1
                s.sound();return None # what was to be heard so far is not
            came=look.sees(INSERTED) # the phone opens nothing by itself from a writable card
            if not opened and (came or look.sees(NOTE) or look.wallpaper and s.ticks-since>20*SECOND): # its application is the last one in the menu
                opened=True
                if came:self.key('end',.5)
                else:self.wait(lambda l:not l.faded,8)
                self.key('menu',.5);self.wait(lambda l:l.icons,10)
                if self.seen.icons and not self.wait(lambda l:not l.flat(120,140,48,28),4):return 'There is no game on this card.'
                for name in ('down',)*9+('right',)*3:self.key(name,.125)
                self.key('select',1);since=s.ticks
            # One that is new to the phone may prepare its files first, for long, with only its title to be seen.
            if s.ticks-since>(40 if look.wallpaper or opened and (look.faded or look.icons) else 150)*SECOND:return 'This card did not start a game.'
        return ''
    def step(self,ppm,span):
        """While a game is on, after every bit of time: 'show' this picture, 'keep' the
        last one, or 'hide' it, because the phone is back in its own screens. After
        half a second of them the game is 'over'."""
        look=Look(ppm)
        if look.outside:
            self.ending+=span;self.titled=-1
            if self.ending>=.5:LOG.note('GAME ended: the phone is back in its own screens');return 'over'
            return 'hide'
        self.ending=0
        self.titled=-1 if not look.barred else 0 if look.empty else span if self.titled<0 else self.titled+span
        return 'show' if self.titled<0 or self.titled>=.65 else 'keep' # a title bar that only passes between two screens is not shown
    def finish(self):
        """Closes the game as a phone does when its card is taken out, with its saves kept."""
        s=self.session
        for name in NAMES:s.command('release '+name)
        inserted,writeprotected=status(s)[1],status(s)[4]
        if inserted:
            try:release(s,writeprotected)
            except StorageError:
                if s.proc.poll() is not None:raise
            s.command('card close');self.run(1.5,False)
        self.key('end',1);LOG.note('GAME closed, its card is out')
        if self.home(20):self.keep()
        else:s.command('restart sync');self.settle()
    def end(self,playing):
        if not self.session:return
        if playing:self.finish()
        self.session.close();self.session=None
