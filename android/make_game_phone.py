"""The phone this app begins with: a QD that has only been through its very first
start, at home and frozen.
  make_game_phone.py CORE ASSETS [FIRST]
CORE: the core for the device's own processor, run directly or through an
emulator; quote it with its runner. Only it can write what it will read. FIRST:
any other core for the long first start, to save time."""
import os,shlex,shutil,subprocess,sys,tempfile
core=shlex.split(sys.argv[1]);assets=os.path.abspath(sys.argv[2]);first=shlex.split(sys.argv[3]) if len(sys.argv)>3 else core;S=104000000
work=tempfile.mkdtemp();memory=os.path.join(work,'rh29','486c7eaa08396786')
# Its date is the firmware's own, 2004: before the clock of any device, which a running phone can only be set forward to.
env={**os.environ,'ITERUM_CONTROL':'1','ITERUM_STATE_DIR':work,'ITERUM_RTC_MODE':'deterministic','ITERUM_OC':'1','ITERUM_RAM':'16','ITERUM_CARD_RECOVERY':'0','ITERUM_BATTERY':'charge 100 load auto charger off'}
class Phone:
    def __init__(self,core):
        self.p=subprocess.Popen([*core,'rh29',assets+'/RH2941.0C1',assets+'/RH2941.026','/dev/null','3500000000000000','bringup'],env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL);self.until('READY')
    def until(self,w):
        while True:
            l=self.p.stdout.readline().decode()
            if not l or l.startswith('ERROR'):raise SystemExit('failed: '+l)
            if l.startswith(w):return
    def do(self,c):self.p.stdin.write((c+'\n').encode());self.p.stdin.flush();self.until('OK')
    def run(self,t):self.do(f'run {int(t*S)}')
    def key(self,k,after):self.do('hold '+k);self.run(.1);self.do('release '+k);self.run(after)
    def quit(self):self.p.stdin.write(b'quit\n');self.p.stdin.close();self.p.stdout.read();self.p.wait()
p=Phone(first);p.run(140)       # it formats its memory
p.key('lsk',6);p.key('lsk',6)   # its questions for the time and the date
p.run(90);p.key('end',5);p.quit()
p=Phone(core);p.run(40);p.key('end',3)
out=os.path.join(assets,'game');shutil.rmtree(out,ignore_errors=True);os.makedirs(out);p.do('freeze '+out+'/clean.phone');p.do('shot '+os.path.join(work,'home.ppm'));p.quit()
for n in sorted(os.listdir(memory)):
    if not n.endswith('.lock'):shutil.copy(os.path.join(memory,n),out)
print(out,sorted((n,os.path.getsize(os.path.join(out,n))) for n in os.listdir(out)),os.path.join(work,'home.ppm'))
