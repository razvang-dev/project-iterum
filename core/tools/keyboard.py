"""PC keyboard and mouse input for the phone's keys. No Tk in here."""
import threading

PHONE_KEYS=(('up','Up'),('down','Down'),('left','Left'),('right','Right'),('select','OK'),('lsk','Left Soft Key'),('rsk','Right Soft Key'),
    ('menu','Menu'),('clear','C'),('edit','Edit'),('send','Call'),('end','End'),('power','Power'),
    *((n,n) for n in '123456789'),('star','*'),('0','0'),('hash','#'))
DEFAULTS={'up':['Up'],'down':['Down'],'left':['Left'],'right':['Right'],'select':['Return','space'],'lsk':['F1','q'],'rsk':['F2','w'],
    'menu':['m','Home'],'clear':['BackSpace'],'edit':['e'],'send':['F3'],'end':['F4','End'],'power':[],
    **{n:[n] for n in '12346890'},'5':['5','x'],'7':['7','z'],'star':['minus','asterisk'],'hash':['equal','numbersign']}
# Used by the launcher itself.
RESERVED={'Escape','F5','F8','F9','F11','F12'}
SLOTS=2
_KEYPAD={'KP_Enter':'Return','KP_Multiply':'asterisk','KP_Divide':'slash','KP_Subtract':'minus','KP_Add':'plus','KP_Decimal':'period',
    'KP_Up':'Up','KP_Down':'Down','KP_Left':'Left','KP_Right':'Right','KP_Home':'Home','KP_End':'End','KP_Prior':'Prior','KP_Next':'Next',
    'KP_Insert':'Insert','KP_Delete':'Delete','KP_Begin':'5',**{f'KP_{n}':str(n) for n in range(10)}}
_NAMES={'Return':'Enter','BackSpace':'Backspace','space':'Space','minus':'-','equal':'=','asterisk':'*','numbersign':'#','slash':'/','backslash':'\\',
    'comma':',','period':'.','semicolon':';','apostrophe':"'",'bracketleft':'[','bracketright':']','grave':'`','plus':'+','Prior':'Page Up','Next':'Page Down',
    'Shift_L':'Left Shift','Shift_R':'Right Shift','Control_L':'Left Ctrl','Control_R':'Right Ctrl','Alt_L':'Left Alt','Alt_R':'Right Alt'}

def key_id(keysym):
    """One name for a PC key, whatever Shift or Caps Lock do to a letter."""
    return keysym.lower() if len(keysym)==1 else keysym
def key_label(key):
    if key.startswith('KP_'):return 'Num '+key_label(_KEYPAD.get(key,key[3:]))
    return _NAMES.get(key,key.upper() if len(key)==1 else key)

def clean_mapping(saved):
    """A usable mapping from saved settings: known keys, each PC key once."""
    if not isinstance(saved,dict):return {k:list(v) for k,v in DEFAULTS.items()}
    used=set();out={}
    for name,_ in PHONE_KEYS:
        keys=saved.get(name,DEFAULTS[name]);out[name]=[]
        for k in keys if isinstance(keys,list) else []:
            if isinstance(k,str) and k and k not in used|RESERVED and len(out[name])<SLOTS:used.add(k);out[name].append(k)
    return out
def lookup(mapping,keysym):
    """Phone key for a PC key. The number pad acts as the matching main keys
    unless it has a mapping of its own."""
    key=key_id(keysym)
    for wanted in (key,_KEYPAD.get(key)):
        for name,keys in mapping.items():
            if wanted in keys:return name
    return None

class KeyFeed:
    """Hands presses to the phone in guest time. A key can be held by several
    sources. Presses shorter than the phone notices are stretched."""
    HOLD=6240000;GAP=3120000 # 60 and 30 ms of the 104 MHz board clock
    def __init__(self):self.lock=threading.Lock();self.reset()
    def reset(self):
        with self.lock:self.sources={};self.events=[];self.changed={};self.down=set()
    def press(self,name,source):
        with self.lock:
            held=self.sources.setdefault(name,set())
            if not held:self.events.append((name,True))
            held.add(source)
    def release(self,name,source):
        with self.lock:
            held=self.sources.get(name,set())
            if source in held:
                held.discard(source)
                if not held:self.events.append((name,False))
    def release_all(self,kind=None):
        """Every source, or those of one kind: sources are (kind, detail)."""
        for name,held in list(self.sources.items()):
            for s in list(held):
                if kind is None or s[0]==kind:self.release(name,s)
    def held(self):
        with self.lock:return {n for n,s in self.sources.items() if s}
    def feed(self,command,ticks):
        """Send what is due at guest time ticks, in order for each key."""
        with self.lock:
            later=[];wait=set();due=[]
            for name,down in self.events:
                since=ticks-self.changed.get(name,-self.HOLD)
                if name in wait or since<(self.GAP if down else self.HOLD):wait.add(name);later.append((name,down));continue
                self.changed[name]=ticks;due.append((name,down));wait.add(name)
            self.events=later
        for name,down in due:command(('hold ' if down else 'release ')+name)
