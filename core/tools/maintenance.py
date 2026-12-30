"""Launch the optional RFs helper from a disposable card, never from C:.
Only standard stock grid layouts with the unique cyan helper icon are
qualified. Refuse any uncertain selection rather than clicking blindly.
"""
from pathlib import Path
import subprocess,sys,tempfile
from storage_client import CoreSession,StorageError,BASE,background_process_options

def pixels(ppm):
    parts=ppm.split(b'\n',3)
    if len(parts)!=4 or parts[0]!=b'P6' or parts[1]!=b'176 208' or parts[2]!=b'255' or len(parts[3])!=176*208*3:
        raise StorageError('Unexpected LCD screenshot format')
    raw=parts[3]
    def color(x,y):
        a=(y*176+x)*3
        return raw[a:a+3]
    return color

def locate_grid(ppm):
    px=pixels(ppm);targets=[];selected=[]
    for r in range(3):
        for c in range(3):
            x,y=c*59,44+r*48
            cyan=sum(px(xx,yy)[0]<30 and px(xx,yy)[1]>210 and px(xx,yy)[2]>210 for yy in range(y,y+41) for xx in range(x,min(x+58,176)))
            if cyan>800:targets.append((r,c))
            left=max(sum(px(xx,yy)==b'\0\0\0' for yy in range(y+3,min(y+45,190))) for xx in range(max(0,x-2),x+3))
            right=max(sum(px(xx,yy)==b'\0\0\0' for yy in range(y+3,min(y+45,190))) for xx in range(x+54,min(x+61,176)))
            if left>=35 and right>=35:selected.append((r,c))
    if len(targets)!=1 or len(selected)!=1:raise StorageError('Cannot safely locate native helper in stock grid. C: not opened; E: remains available.')
    return selected[0],targets[0]

def start_maintenance(board,mcu,ppm,profile,state_dir=None,diagnostic=None,options=None):
    temp=tempfile.TemporaryDirectory(prefix='iterum-browse-')
    image=Path(temp.name)/'service.img'
    try:
        subprocess.run([sys.executable,str(BASE/'tools/make_card.py'),'build',str(BASE/'guest/package'),str(image),'8'],check=True,stdout=subprocess.DEVNULL,**background_process_options())
        s=CoreSession(board,mcu,ppm,str(image),profile,False,True,state_dir=state_dir,options=options)
        s.maintenance_temp=temp
    except Exception:
        temp.cleanup();raise
    try:
        s.run(6500000000)
        s.key('menu');s.run(400000000)
        for _ in range(8):
            frame=s.shot()
            if diagnostic:Path(diagnostic).write_bytes(frame)
            sel,goal=locate_grid(frame)
            if sel==goal:
                # Only open the native helper when the stock selection frame
                # is visibly over its unique icon.
                s.key('select');s.run(450000000)
                if s.status():return s
                raise StorageError('Native helper did not respond; C: not opened')
            dy=goal[0]-sel[0];dx=goal[1]-sel[1]
            s.key('down' if dy>0 else 'up' if dy<0 else 'right' if dx>0 else 'left')
            s.run(30000000)
        raise StorageError('Native helper could not be selected')
    except Exception:
        s.close();temp.cleanup();raise

def close_maintenance(s):
    # Normal guest power-off rather than forcibly terminating a running OS.
    try:
        s.key('end');s.run(150000000)
        s.command('key power 400000000')
        s.run(1400000000)
    except StorageError as e:
        # The power-off line precedes profile/card writes and process exit.
        if not str(e).startswith('POWER OFF:'):raise
        s.proc.communicate(timeout=30)
        if s.proc.returncode:raise StorageError('Maintenance shutdown could not save the phone profile')
    finally:
        s.close()
        s.maintenance_temp.cleanup()

class BrowseClient:
    def __init__(self,mmc=None):
        self.mmc=mmc;self.phone=None
    def client(self,path):
        if path[0].upper()=='C':
            if self.phone is None:raise StorageError('Click Connect C: to start the temporary native service.')
            return self.phone
        if self.mmc is None:raise StorageError('No MMC selected.')
        return self.mmc
    def list(self,path):return self.client(path).list(path)
    def volume(self,path):return self.client(path).volume(path)
    def upload(self,src,dst):return self.client(dst).upload(src,dst)
    def download(self,src,dst,entry=None):return self.client(src).download(src,dst,entry)
    def mkdir(self,path):return self.client(path).mkdir(path)
    def delete(self,path,entry):return self.client(path).delete(path,entry)
    def rename(self,src,dst):return self.client(src).rename(src,dst)
    def copy(self,src,dst,entry):
        # Stage a guest file/folder only for a cross-drive transfer. Host
        # temporary directory is cleaned automatically, not placed on C:.
        with tempfile.TemporaryDirectory(prefix='iterum-transfer-') as root:
            join('E:\\',entry.name)
            source=Path(root)/entry.name
            self.download(src,source,entry);self.upload(source,dst)
    def move(self,src,dst,entry):
        if src[0].upper()==dst[0].upper():self.rename(src,dst)
        else:self.copy(src,dst,entry);self.delete(src,entry)
