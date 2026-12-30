"""Gets a game card ready for the phone at once. The phone compares nokia.dat on
the card with the card's ID. Finding the original ID of a non-ECP dump can take
minutes, so the core pairs the card with an ID and a nokia.dat that belong
together. Everything is done on a copy; the image itself changes only on commit()."""
import os
from pathlib import Path
import shutil
import time
from storage_client import CoreSession,StorageError

CACHE='.iterum-recovered-cid';ORIGINAL='.iterum-original-nokia.dat'

def needed(card,facts):
    """Only for a game card whose ID ITERUM does not know yet."""
    return bool(facts and (facts.get('blank') or facts['nokia'] and not facts['ecp'] and not Path(str(card)+CACHE).is_file()))

class Prepared:
    def __init__(self,card,copy,changed):self.card=Path(card);self.copy=copy;self.changed=changed
    def commit(self):
        """The new nokia.dat, the ID beside the card and the dump's own nokia.dat."""
        for side in (ORIGINAL,CACHE):
            if Path(str(self.copy)+side).is_file():shutil.copyfile(str(self.copy)+side,str(self.card)+side)
        if self.changed:
            part=Path(str(self.card)+'.iterum-part')
            try:shutil.copyfile(self.copy,part);os.replace(part,self.card)
            finally:part.unlink(missing_ok=True)
        self.drop()
    def drop(self):shutil.rmtree(self.copy.parent,ignore_errors=True)

def prepare(session,card):
    """With the core of a phone, running or not."""
    import tempfile
    folder=Path(tempfile.mkdtemp(prefix='iterum-card-'));copy=folder/'card.img'
    try:
        shutil.copyfile(card,copy);session.command('card prepare '+str(copy))
        while session.command('card prepared')[-1].split()[1]=='busy':time.sleep(.02)
        with open(card,'rb') as a,open(copy,'rb') as b:
            changed=os.path.getsize(card)!=os.path.getsize(copy)
            while not changed:
                x=a.read(1<<20)
                if x!=b.read(1<<20):changed=True
                if not x:break
        return Prepared(card,copy,changed)
    except BaseException:shutil.rmtree(folder,ignore_errors=True);raise

def prepare_alone(board,mcu,ppm,card):
    """Before the phone starts: a core of its own, without a card or a saved phone."""
    session=CoreSession(board,mcu,ppm,options={'ITERUM_FRESH':'1'})
    try:return prepare(session,card)
    finally:session.close()
