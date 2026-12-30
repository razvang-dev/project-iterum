"""This computer's own battery, for a phone that follows it."""
import os
from pathlib import Path

def windows():
    import ctypes
    class Status(ctypes.Structure):
        _fields_=[('line',ctypes.c_ubyte),('flag',ctypes.c_ubyte),('percent',ctypes.c_ubyte),('saver',ctypes.c_ubyte),('life',ctypes.c_ulong),('full',ctypes.c_ulong)]
    s=Status()
    if not ctypes.windll.kernel32.GetSystemPowerStatus(ctypes.byref(s)):return None
    if s.flag==255 or s.flag&128 or s.percent>100:return None # unknown, no battery
    return s.percent,s.line==1
def linux(root='/sys/class/power_supply'):
    level=None;plugged=False
    for d in sorted(Path(root).iterdir()):
        read=lambda n:(d/n).read_text().strip()
        try:
            kind=read('type')
            if kind=='Battery' and level is None and not ((d/'scope').is_file() and read('scope')=='Device'):
                level=max(0,min(100,int(read('capacity'))));plugged|=read('status') in ('Charging','Full','Not charging')
            elif kind!='Battery':plugged|=read('online')=='1'
        except (OSError,ValueError):continue
    return None if level is None else (level,plugged)
def host_power():
    """(percent, on its charger), or None on a computer without a battery."""
    try:return windows() if os.name=='nt' else linux()
    except (OSError,AttributeError,ValueError):return None
