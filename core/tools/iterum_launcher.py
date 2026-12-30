#!/usr/bin/env python3
"""ITERUM desktop launcher and live Symbian filesystem manager."""
from __future__ import annotations
import concurrent.futures as futures
import os
import json
import pathlib
import re
import subprocess
import platform
import sys
import time
import webbrowser
import tkinter as tk
from tkinter import ttk, filedialog, messagebox, simpledialog
from storage_client import CoreSession,identify,CardIdentity,card_id_of,StorageClient,StorageError,join,parent,executable,BASE,background_process_options
from maintenance import BrowseClient,start_maintenance,close_maintenance
from mmc_browse import MMCClient
from keyboard import PHONE_KEYS,DEFAULTS,RESERVED,SLOTS,KeyFeed,clean_mapping,key_id,key_label,lookup
from sound_out import Player
from qd_swap import safe_eject,reinsert,remount,swap_card,status as card_status
from host_power import host_power
import phone_reset
from debug_log import LOG,Performance
from game_mode import GameMode
from texts import readme_document
from asset_paths import AssetPaths
import card_ready
from game_card import build_card,card_facts,card_name,differences,parse_mmc_id,format_mmc_id

VERSION='v0.51.1-internal'
NO_ADSP='none'
def find_adsp(mcu,version):
    """The audio firmware Nokia ships beside the N-Gage's MCU file, such as
    E403A400H450.USB: E, the phone version it came with, A, its own version."""
    if not mcu:return None
    try:files=sorted(p for p in pathlib.Path(mcu).parent.iterdir() if re.fullmatch(r'e\d{3}a\d{3}h\d{3}\.usb',p.name,re.I) and p.is_file())
    except OSError:return None
    number=version[1:].replace('.','').split()[0].lstrip('0') if version[1:] else ''
    def distance(p):n=p.name[1:4];return n[0]!=number[:1],n!=number,abs(int(n)-int(number or 0))
    return min(files,key=distance) if files else None
DEVICES={'nem4':'N-Gage (NEM-4)','rh29':'N-Gage QD (RH-29)','rh47':'N-Gage QD (RH-47)'}
QD=('rh29','rh47')
RH47_TAC='01033900' # the RH-47 firmware accepts only this type code
SPEEDS=((1,'Stock (104 MHz)'),(2,'2x (208 MHz)'),(3,'3x (312 MHz)'),(4,'4x (416 MHz)'),(6,'6x (624 MHz)'),(8,'8x (832 MHz)'))
MEMORY=((16,'Stock (16 MB)'),(24,'24 MB'),(32,'32 MB'))
FILTERS=(('nearest','None (sharp pixels)'),('smooth','Smooth'),('lcd','N-Gage LCD'),('smooth-lcd','Smooth + N-Gage LCD'))
GRID=((0,'Off'),(30,'Light'),(60,'Normal'),(100,'Strong'))
TONE=((0,'Off'),(20,'Light'),(40,'Normal'),(100,'Strong'))
SAMPLE=.25;SPAN=1.5 # seconds between readings of the speed and FPS display, and averaged by it
SLICE=1/30 # of a second: the phone runs, takes keys and shows its picture this often
TYPING={'TEntry','Entry','TCombobox','Text','Treeview','Listbox'} # widgets that use the keyboard themselves
VOLUMES=((100,'Full'),(75,'75%'),(50,'50%'),(25,'25%'))
TIMING=(('measured','Measured on a real N-Gage (default)'),('cycles','ARM920T cycle model'),('flat','One tick per instruction'))
ECP_WARNING='An ECP-protected game was detected on this card.\n\nOriginal N-Gage game cards are read-only. On a writable card a protected game can permanently damage its own files.\n\nEnable read-only? (recommended)'
ID_WARNING='This is an ECP-protected game. With a wrong card ID it may refuse to run, and on a writable card it can permanently damage its own files.\n\n'
BATTERY=(('pc','Same as this PC'),('off','Always full'),('100','100%'),('75','75%'),('50','50%'),('25','25%'),('15','15%'))

class AssetVar(tk.StringVar):
    """Display a portable path in Tk; return a resolved path to emulator code."""
    def __init__(self,assets,master=None):
        self.assets=assets
        super().__init__(master=master,value='')
    def set(self,value):
        super().set(self.assets.reference(value))
    def get(self):
        return self.assets.absolute(super().get())

class Launcher(GameMode,tk.Tk):
    def __init__(self):
        super().__init__()
        self.title(f'Project ITERUM {VERSION}')
        if os.name=='nt' and (BASE/'ITERUM.ico').is_file():
            try:self.iconbitmap(default=str(BASE/'ITERUM.ico'))
            except tk.TclError:pass
        self.session=None;self.busy=False;self.pending=[];self.closing=False;self.opening_browse=False
        self.executor=futures.ThreadPoolExecutor(max_workers=1)
        self.board=tk.StringVar(value='nem4')
        self.profile=tk.StringVar(value='default');self.rw=tk.BooleanVar(value=True)
        self.job=None;self.facts=None;self.checked=None;self.before=None;self.readied=None
        self.settings=pathlib.Path(os.getenv('LOCALAPPDATA') or pathlib.Path.home()/'.config')/'ITERUM'/'launcher.json'
        try:pref=json.loads(self.settings.read_text())
        except (OSError,ValueError):pref={}
        if not isinstance(pref,dict):pref={}
        self.assets=AssetPaths(BASE,pref.get('last_browse'))
        self.mcu=AssetVar(self.assets);self.ppm=AssetVar(self.assets);self.card=AssetVar(self.assets)
        LOG.place(self.settings.parent);LOG.set(pref.get('debug_log') is True);self.debug=tk.BooleanVar(value=LOG.on);self.performance=Performance()
        def choice(key,allowed,default):
            v=pref.get(key,default);return v if v in allowed else default
        self.sync=tk.BooleanVar(value=pref.get('sync_pc_clock') is True)
        self.scale=tk.IntVar(value=choice('screen_scale',(1,2,3),2))
        self.detached_scale=tk.IntVar(value=choice('detached_scale',range(1,9),3))
        self.detached=tk.BooleanVar(value=pref.get('screen_detached') is True)
        self.builtin=tk.BooleanVar(value=pref.get('builtin_screen') is not False or not self.detached.get())
        self.on_top=tk.BooleanVar(value=pref.get('screen_on_top') is True)
        self.window=None
        self.filter=tk.StringVar(value=choice('lcd_filter',[x[0] for x in FILTERS],'smooth-lcd'))
        self.grid_level=tk.IntVar(value=choice('lcd_grid',[x[0] for x in GRID],60))
        self.tone_level=tk.IntVar(value=choice('lcd_tone',[x[0] for x in TONE],40))
        self.speed=tk.IntVar(value=choice('cpu_speed',[s[0] for s in SPEEDS],1))
        self.memory=tk.IntVar(value=choice('memory_mib',(16,24,32),16))
        self.battery=tk.StringVar(value=choice('battery',[b[0] for b in BATTERY],'pc'));self.battery_sent=None;self.host=(0,None)
        self.charger=tk.BooleanVar(value=pref.get('charger') is True)
        try:self.networks=json.loads((BASE/'tools/networks.json').read_text(encoding='utf8'))['networks']
        except (OSError,ValueError,KeyError):self.networks=[]
        self.network=tk.StringVar(value=choice('roaming',[n['code'] for n in self.networks],''))
        self.imei=pref.get('imei') if isinstance(pref.get('imei'),str) else ''
        self.bt_firmware=tk.BooleanVar(value=pref.get('bluetooth_firmware') is True)
        self.radio_dsp=tk.BooleanVar(value=pref.get('cellular_dsp') is True)
        self.rw.set(pref.get('card_writable') is not False)
        self.card_search=tk.BooleanVar(value=pref.get('card_original_id') is True)
        self.id_mode=tk.StringVar(value='auto')
        cards=pref.get('cards');self.cards={self.assets.absolute(k):v for k,v in cards.items() if k and isinstance(v,dict)} if isinstance(cards,dict) else {}
        self.keyboard=tk.BooleanVar(value=pref.get('keyboard') is not False)
        self.keymap=clean_mapping(pref.get('keys'));self.keys_in=KeyFeed();self.pressed={};self.releasing={};self.lit=set()
        self.sound_on=tk.BooleanVar(value=pref.get('sound') is not False)
        self.authentic_speaker=tk.BooleanVar(value=pref.get('authentic_speaker') is not False)
        self.volume=tk.IntVar(value=choice('volume',[x[0] for x in VOLUMES],100))
        self.player=None;self.due=0;self.drawn=0
        self.timing=tk.StringVar(value=choice('timing',[x[0] for x in TIMING],'measured'))
        self.temporary=tk.BooleanVar(value=False)
        self.speed_asked=None
        adsp=pref.get('adsp_firmware');self.adsp=tk.StringVar(value=adsp if adsp==NO_ADSP else self.assets.reference(adsp) if isinstance(adsp,str) else '')
        recent=pref.get('recent',[]);recent=recent if isinstance(recent,list) else []
        self.recent=[[self.assets.reference(x) for x in r] for r in recent if isinstance(r,list) and len(r)==2 and all(isinstance(x,str) for x in r)][:6]
        self.paused=tk.BooleanVar(value=False);self.info=None;self.frame=None;self.views={};self.can_filter=True;self.stale=True
        self.state=tk.StringVar(value='Phone off');self.manager=None
        self.speed_text=tk.StringVar();self.fps_text=tk.StringVar();self.game_prepare(pref)
        ttk.Label(self,textvariable=self.state,relief='sunken',anchor='w',padding=(6,3),wraplength=680).pack(side='bottom',fill='x')
        self.config=ttk.Frame(self,padding=(10,10,0,10));self.config.pack(side='left',fill='y')
        self.locked=[] # not to be changed while the phone runs
        def group(title):
            g=ttk.LabelFrame(self.config,text=title,padding=10);g.pack(fill='x',pady=(0,10));return g
        def field(parent,title,var):
            ttk.Label(parent,text=title).pack(anchor='w');row=ttk.Frame(parent);row.pack(fill='x',pady=(1,8))
            e=ttk.Entry(row,textvariable=var,width=26);e.pack(side='left',fill='x',expand=True);self.locked.append(e)
            def end(*_):self.after(60,lambda:e.winfo_exists() and self.focus_get() is not e and e.xview_moveto(0 if isinstance(var,AssetVar) and not pathlib.Path(tk.StringVar.get(var)).is_absolute() else 1)) # show the relative prefix, or the external file name
            var.trace_add('write',end);e.bind('<Configure>',end);e.bind('<FocusOut>',end)
            return row
        g=group('Phone')
        ttk.Label(g,text='Device').pack(anchor='w')
        if pref.get('device') in DEVICES:self.board.set(pref['device'])
        self.device=tk.StringVar(value=DEVICES[self.board.get()])
        box=ttk.Combobox(g,textvariable=self.device,values=list(DEVICES.values()),state='readonly');box.pack(fill='x',pady=(1,8));self.locked.append(box)
        self.noted=self.board.get();self.chosen=None
        saved=pref.get('device_firmware');self.device_firmware={k:[self.assets.reference(x) for x in v] for k,v in saved.items() if k in DEVICES and isinstance(v,list) and len(v)==2 and all(isinstance(x,str) for x in v)} if isinstance(saved,dict) else {}
        box.bind('<<ComboboxSelected>>',lambda _:(box.selection_clear(),self.device_chosen(next(k for k,v in DEVICES.items() if v==self.device.get()))))
        self.board.trace_add('write',lambda *_:self.device.set(DEVICES[self.board.get()]))
        for title,var in (('MCU firmware',self.mcu),('PPM firmware (empty if built into MCU)',self.ppm)):
            b=ttk.Button(field(g,title,var),text='Browse',command=lambda v=var:self.pick(v));b.pack(side='left',padx=(4,0));self.locked.append(b)
        self.firmware=tk.StringVar(value='No firmware selected')
        self.firmware_label=ttk.Label(g,textvariable=self.firmware,wraplength=270);self.firmware_label.pack(anchor='w')
        g=group('Memory card')
        b=ttk.Menubutton(field(g,'Card image, game .zip or folder',self.card),text='Browse');b.pack(side='left',padx=(4,0))
        m=b['menu']=tk.Menu(b,tearoff=False);self.card_sources(m)
        self.card_text=tk.StringVar();ttk.Label(g,textvariable=self.card_text,wraplength=270).pack(anchor='w')
        for var in (self.card,self.rw):var.trace_add('write',lambda *_:self.describe_card())
        self.describe_card()
        self.power=ttk.Button(self.config,text='Start phone',command=self.switch);self.power.pack(fill='x',ipady=6)
        ttk.Button(self.config,text='Game Mode',command=self.game_on).pack(fill='x',pady=(6,0))
        row=ttk.Frame(self.config);row.pack(fill='x',pady=(6,0));self.power_keys=[]
        for i,(label,cmd) in enumerate((('Power (short press)','key power'),('Power (long press)','key power 400000000'))):
            b=ttk.Button(row,text=label,command=lambda c=cmd:self.control(c));b.grid(row=0,column=i,sticky='ew',padx=(0 if not i else 4,0));row.columnconfigure(i,weight=1);self.power_keys.append(b)
        self.lock(False)
        g=group('Performance');g.pack_configure(pady=(12,0));g.columnconfigure(1,weight=1)
        def chooser(row,title,var,values,changed):
            ttk.Label(g,text=title).grid(row=row,column=0,sticky='w',padx=(0,10),pady=2)
            names=dict(values);shown=tk.StringVar();var.trace_add('write',lambda *_:shown.set(names[var.get()]));shown.set(names[var.get()])
            box=ttk.Combobox(g,textvariable=shown,values=list(names.values()),state='readonly',width=16);box.grid(row=row,column=1,sticky='ew',pady=2)
            def chosen(_):
                value=next(k for k,v in names.items() if v==shown.get());box.selection_clear()
                self.focus_set() # so that the PC keyboard goes to the phone again
                if value!=var.get():var.set(value);changed()
            box.bind('<<ComboboxSelected>>',chosen)
        chooser(0,'CPU speed',self.speed,SPEEDS,self.speed_changed)
        chooser(1,'Memory',self.memory,MEMORY,self.setting)
        self.samples=[];self.count_frames=True
        for row,title,var in ((2,'Running at',self.speed_text),(3,'Frame rate',self.fps_text)):
            ttk.Label(g,text=title).grid(row=row,column=0,sticky='w',padx=(0,10),pady=2)
            value=ttk.Label(g,textvariable=var);value.grid(row=row,column=1,sticky='w',pady=2)
            if row==2:self.speed_label=value
        self.no_reading()
        phone=self.phone_area=ttk.Frame(self,padding=10);phone.pack(side='left',fill='both',expand=True)
        self.screen=tk.Label(phone,bg='#16191f');self.screen.pack(pady=4)
        layout=[('Left Soft Key','lsk'),('Menu','menu'),('Right Soft Key','rsk'),('C','clear'),('↑','up'),('Edit','edit'),('←','left'),('OK','select'),('→','right'),('Call','send'),('↓','down'),('End','end'),('1','1'),('2','2'),('3','3'),('4','4'),('5','5'),('6','6'),('7','7'),('8','8'),('9','9'),('*','star'),('0','0'),('#','hash')]
        keys=self.keys=ttk.Frame(phone);keys.pack(fill='x')
        self.buttons={}
        for i,(label,key) in enumerate(layout):
            b=self.buttons[key]=ttk.Button(keys,text=label,takefocus=False);b.grid(row=i//3,column=i%3,sticky='ew',padx=1,pady=1)
            b.bind('<ButtonPress-1>',lambda _,k=key:self.phone_key(k,('mouse',k),True));b.bind('<ButtonRelease-1>',lambda _,k=key:self.phone_key(k,('mouse',k),False))
        self.screen.bind('<Button-1>',lambda _:self.focus_set())
        for col in range(3):keys.columnconfigure(col,weight=1)
        self.build_menu();self.show(None);self.resizable(False,False)
        if self.detached.get():self.detach()
        if self.recent and pathlib.Path(self.assets.absolute(self.recent[0][0])).is_file():self.open_recent(*self.recent[0]) # carry on with the last firmware
        self.protocol('WM_DELETE_WINDOW',self.close)
        self.after(100,self.poll_phone)
    def card_sources(self,m):
        m.add_command(label='Open card image or game .zip...',command=lambda:self.pick(self.card))
        m.add_command(label='Open folder as a card...',command=self.pick_folder)
    def asset_browse(self,kind,directory=False,**kwargs):
        kwargs.update(initialdir=self.assets.initialdir(kind),parent=self)
        chooser=filedialog.askdirectory if directory else filedialog.askopenfilename
        path=chooser(**kwargs)
        if not path:return ''
        reference=self.assets.remember(kind,path,directory)
        self.save_settings()
        return reference
    def browse_card_file(self):
        return self.asset_browse('rom',title='Memory card image or game .zip',filetypes=[('Cards and game dumps','*.img *.bin *.mmc *.zip'),('All files','*')])
    def pick_folder(self):
        if self.card_busy():return
        p=self.asset_browse('rom',directory=True,title='Folder to copy onto a memory card',mustexist=True)
        if not p:return
        if self.game:self.game_import(p)
        else:self.open_card(p,self.change_card)
    def describe_card(self):
        """One line on the selected card, once it has been looked at."""
        text='No card' if not self.card.get() else ''
        if self.card.get() and self.checked==self.card_key():
            f=self.facts;text=f"{f['mib']} MB"+(f", {f['files']} file{'s'*(f['files']!=1)}" if f['files'] is not None else ', not formatted')+(', writable' if self.rw.get() else ', read-only')
            if f['ecp']:text+='\nECP-protected game'
        self.card_text.set(text)
    def lock(self,on):
        for w in self.locked:w.state(['disabled' if on else '!disabled'])
        for w in self.power_keys:w.state(['!disabled' if on else 'disabled'])
    def build_menu(self):
        bar=tk.Menu(self,tearoff=False)
        def menu(title,parent=bar,**kw):
            m=tk.Menu(parent,tearoff=False,**kw);parent.add_cascade(label=title,menu=m);return m
        f=self.file_menu=menu('File')
        f.add_command(label='Open MCU firmware...',accelerator='Ctrl+O',command=lambda:self.pick(self.mcu))
        f.add_command(label='Open PPM firmware...',command=lambda:self.pick(self.ppm))
        f.add_command(label='Clear PPM',command=self.clear_ppm)
        self.recent_menu=menu('Recent firmware',f)
        f.add_separator()
        f.add_command(label='Save screenshot...',accelerator='F12',command=self.save_screen)
        f.add_command(label='Save screenshot (original 176 x 208)...',command=lambda:self.save_screen(True))
        f.add_separator();f.add_command(label='Exit',command=self.close)
        p=self.phone_menu=menu('Phone')
        p.add_command(label='Start',accelerator='F5',command=self.switch)
        p.add_command(label='Restart',accelerator='Ctrl+R',command=self.restart)
        p.add_checkbutton(label='Pause',accelerator='F8',variable=self.paused,command=self.pause)
        p.add_separator()
        p.add_command(label='Device profile...',command=self.edit_profile)
        p.add_separator()
        p.add_command(label='Power (short press)',command=lambda:self.control('key power'))
        p.add_command(label='Power (long press)',command=lambda:self.control('key power 400000000'))
        p.add_separator()
        p.add_command(label='Reset the settings...',accelerator=phone_reset.SETTINGS,command=lambda:self.reset(phone_reset.SETTINGS))
        p.add_command(label='Reset everything...',accelerator=phone_reset.EVERYTHING,command=lambda:self.reset(phone_reset.EVERYTHING))
        p.add_separator()
        p.add_checkbutton(label='Game Mode',variable=self.game_var,command=self.game_toggled)
        v=self.view_menu=menu('View')
        v.add_checkbutton(label='Screen in a separate window',accelerator='F9',variable=self.detached,command=self.detach)
        m=menu('Separate window size',v)
        for k in range(1,9):m.add_radiobutton(label=f'{k}x ({176*k} x {208*k})',variable=self.detached_scale,value=k,command=self.size_window)
        v.add_command(label='Full screen',accelerator='F11',command=self.full_screen)
        v.add_checkbutton(label='Always on top',variable=self.on_top,command=self.keep_on_top)
        v.add_separator()
        v.add_checkbutton(label='Show built-in screen',variable=self.builtin,command=self.show_builtin)
        m=menu('Built-in screen size',v)
        for k in (1,2,3):m.add_radiobutton(label=f'{k}x ({176*k} x {208*k})',variable=self.scale,value=k,command=self.display_changed)
        v.add_separator()
        m=self.filter_menu=menu('LCD filter',v)
        for k,label in FILTERS:m.add_radiobutton(label=label,variable=self.filter,value=k,command=self.display_changed)
        m.add_separator()
        for title,levels,var in (('Pixel grid',GRID,self.grid_level),('LCD tone',TONE,self.tone_level)):
            sub=menu(title,m)
            for k,label in levels:sub.add_radiobutton(label=label,variable=var,value=k,command=self.display_changed)
        c=self.card_menu=menu('Card')
        self.card_sources(c)
        n=menu('New memory card',c)
        from native_presets import SIZES
        for size in SIZES:n.add_command(label=f'{size} MB...',command=lambda s=size:self.preset_card(s))
        c.add_command(label='Remove the MMC',command=self.remove_card)
        c.add_separator()
        c.add_checkbutton(label='Read-only',variable=self.rw,onvalue=False,offvalue=True,command=self.rw_changed)
        m=menu('Card ID',c)
        for k,label in (('auto','Automatic, from ECP data or nokia.dat'),('manual','Entered by hand'),('generic','Generic memory card')):
            m.add_radiobutton(label=label,variable=self.id_mode,value=k,command=self.id_mode_changed)
        m.add_separator()
        m.add_checkbutton(label='Calculate the original ID of non-ECP cards (can take minutes)',variable=self.card_search,command=self.setting)
        c.add_command(label='Enter or read MMC ID...',command=self.card_dialog)
        c.add_separator()
        c.add_command(label='Browse storage...',command=self.open_manager)
        o=self.options_menu=menu('Options')
        m=menu('Keyboard',o)
        m.add_checkbutton(label='Use the PC keyboard',variable=self.keyboard,command=self.keyboard_changed)
        m.add_command(label='Key mapping...',command=lambda:KeyDialog(self))
        m=menu('Sound',o)
        m.add_checkbutton(label='Play sound',variable=self.sound_on,command=self.sound_changed)
        m.add_radiobutton(label='Authentic N-Gage',variable=self.authentic_speaker,value=True,command=self.sound_changed)
        m.add_radiobutton(label='Clean audio',variable=self.authentic_speaker,value=False,command=self.sound_changed)
        m.add_separator()
        for k,label in VOLUMES:m.add_radiobutton(label='Volume: '+label,variable=self.volume,value=k,command=self.sound_changed)
        o.add_separator()
        m=menu('CPU speed',o)
        for k,label in SPEEDS:m.add_radiobutton(label=label,variable=self.speed,value=k,command=self.speed_changed)
        m=menu('Memory',o)
        for k,label in MEMORY:m.add_radiobutton(label=label,variable=self.memory,value=k,command=self.setting)
        m=menu('Battery',o)
        for k,label in BATTERY:m.add_radiobutton(label=label,variable=self.battery,value=k,command=self.battery_changed)
        m.add_separator();m.add_checkbutton(label='Charger connected',variable=self.charger,command=self.battery_changed);self.battery_menu=m;m.configure(postcommand=self.update_menu)
        m=menu('Network',o)
        m.add_radiobutton(label='Home (ITERUM)',variable=self.network,value='',command=self.setting)
        m.add_separator()
        away=[n for n in self.networks if n['code']!='001 01']
        for i,n in enumerate(away):m.add_radiobutton(label=f"{n['name']}  ({n['code']})",variable=self.network,value=n['code'],command=self.setting,columnbreak=bool(i) and i%25==0)
        o.add_command(label='IMEI...',command=self.edit_imei)
        o.add_separator()
        o.add_checkbutton(label='Sync date and time with PC at startup',variable=self.sync,command=self.setting)
        o.add_checkbutton(label='Temporary phone (nothing is saved)',variable=self.temporary,command=self.setting)
        o.add_separator()
        m=menu('Timing',o)
        for k,label in TIMING:m.add_radiobutton(label=label,variable=self.timing,value=k,command=self.setting)
        m=self.adsp_menu=menu('Audio DSP firmware (N-Gage only)',o)
        m.add_radiobutton(label='Automatic',variable=self.adsp,value='',command=self.setting)
        m.add_radiobutton(label='None (no music)',variable=self.adsp,value=NO_ADSP,command=self.setting)
        m.add_command(label='Choose file...',command=self.pick_adsp)
        m=menu('Experimental',o)
        m.add_checkbutton(label="Run the Bluetooth module's own firmware",variable=self.bt_firmware,command=self.setting)
        m.add_checkbutton(label="Run the cellular DSP's own program",variable=self.radio_dsp,command=self.setting)
        o.add_command(label='Restore stock settings',command=self.stock)
        t=menu('Tools')
        t.add_command(label='Firmware details...',command=self.firmware_details)
        t.add_separator();t.add_checkbutton(label='Debug log (for compatibility research)',variable=self.debug,command=self.debug_changed)
        t.add_command(label='Save the debug log...',command=self.debug_save);t.add_command(label='Clear the debug log',command=self.debug_clear)
        h=menu('Help')
        h.add_command(label='About ITERUM...',command=self.about)
        self.file_menu.configure(postcommand=self.update_menu);self.phone_menu.configure(postcommand=self.update_menu);self.filter_menu.configure(postcommand=self.update_menu);self.view_menu.configure(postcommand=self.update_menu)
        self.options_menu.configure(postcommand=self.update_menu);self.card_menu.configure(postcommand=self.update_menu);self.adsp_menu.configure(postcommand=self.update_menu)
        # self.config is the settings panel here, so the Tk call is configure.
        self.configure(menu=bar)
        self.bind_keys(self)
        self.update_menu()
    def bind_keys(self,window):
        for key,action in (('<Control-o>',lambda:self.pick(self.mcu)),('<F5>',self.switch),('<Control-r>',self.restart),('<F8>',self.toggle_pause),('<F9>',self.toggle_window),('<F11>',self.full_screen),('<F12>',self.save_screen)):
            window.bind(key,lambda _,a=action:(a(),'break')[1])
        window.bind('<KeyPress>',self.pc_key_down);window.bind('<KeyRelease>',self.pc_key_up)
        window.bind('<FocusOut>',lambda e,w=window:self.release_keys('pc') if e.widget is w else None)
    # Input. The phone gets keys at the start of each slice, see poll_phone.
    def phone_key(self,name,source,down):
        if down:
            if self.game: # the phone itself is out of reach: only what a game uses
                if name=='end':self.after_idle(self.game_leave);return
                if not self.playing or self.game_hold or name in ('power','menu'):return
            if not self.session or self.paused.get() or self.opening_browse or self.manager:return
            self.keys_in.press(name,source)
        else:self.keys_in.release(name,source)
        self.light_keys()
    def pc_key_down(self,event):
        code=event.keycode
        if code in self.releasing: # X11 repeats a held key as release and press
            self.after_cancel(self.releasing.pop(code));return
        if code in self.pressed or not self.keyboard.get() or not (self.session or self.game):return
        if self.typing():return
        # Leave Ctrl shortcuts alone, unless Ctrl itself is a phone key.
        if event.state&4 and not any(k.startswith('Control') for v in self.keymap.values() for k in v):return
        name=lookup(self.keymap,event.keysym)
        if name:self.pressed[code]=name;self.phone_key(name,('pc',code),True);return 'break'
    def pc_key_up(self,event):
        code=event.keycode
        if code in self.pressed and code not in self.releasing:self.releasing[code]=self.after(15,lambda:self.pc_released(code))
    def pc_released(self,code):
        self.releasing.pop(code,None);name=self.pressed.pop(code,None)
        if name:self.phone_key(name,('pc',code),False)
    def typing(self):
        try:w=self.focus_get()
        except KeyError:return True # a Tk-internal popup such as a drop-down list
        return w is not None and w.winfo_class() in TYPING
    def release_keys(self,kind=None):
        if kind in (None,'pc'):
            for timer in self.releasing.values():self.after_cancel(timer)
            self.releasing.clear();self.pressed.clear()
        self.keys_in.release_all(kind);self.light_keys()
    def light_keys(self):
        held=self.keys_in.held()
        for name in held^self.lit:
            if name in self.buttons:self.buttons[name].state(['pressed' if name in held else '!pressed'])
        self.lit=held
    def keyboard_changed(self):self.release_keys('pc');self.save_settings()
    # Sound
    def sound_changed(self):
        self.save_settings()
        if self.player:self.player.volume=self.volume.get();self.player.authentic=self.authentic_speaker.get()
        if self.session:self.start_sound()
    def start_sound(self):
        if not self.sound_on.get():self.stop_sound();return
        if self.player:return
        try:self.player=Player(authentic=self.authentic_speaker.get());self.player.volume=self.volume.get()
        except OSError as e:self.state.set('No sound: '+str(e))
    def stop_sound(self):
        if self.player:self.player.close();self.player=None
    def update_menu(self):
        off='disabled' if self.session or self.busy_starting() else 'normal';on='normal' if self.session else 'disabled'
        for label in ('Open MCU firmware...','Open PPM firmware...','Clear PPM'):self.file_menu.entryconfigure(label,state=off)
        card='disabled' if self.card_busy() else 'normal'
        for label in ('Open card image or game .zip...','Open folder as a card...','New memory card'):self.card_menu.entryconfigure(label,state=card)
        self.card_menu.entryconfigure('Remove the MMC',state=card if self.card.get() else 'disabled')
        self.battery_menu.entryconfigure('Charger connected',state='disabled' if self.battery.get() in ('pc','off') else 'normal')
        for label in ('Card ID','Enter or read MMC ID...'):self.card_menu.entryconfigure(label,state='normal' if self.card.get() else 'disabled')
        self.id_mode.set(self.card_entry().get('id_mode','auto'))
        found=find_adsp(self.mcu.get(),(self.info or {}).get('version',''));own=self.adsp.get() not in ('',NO_ADSP)
        self.adsp_menu.entryconfigure(0,label='Automatic'+(f' ({found.name})' if found else ' (none next to the MCU file)'))
        self.adsp_menu.entryconfigure(2,label='Choose file...'+(f'  (now {pathlib.Path(self.adsp.get()).name})' if own else ''))
        self.file_menu.entryconfigure('Recent firmware',state=off if self.recent else 'disabled')
        for label in ('Save screenshot...','Save screenshot (original 176 x 208)...'):self.file_menu.entryconfigure(label,state='normal' if self.frame else 'disabled')
        for label in ('Separate window size','Always on top','Show built-in screen'):self.view_menu.entryconfigure(label,state='normal' if self.window else 'disabled')
        for label in ('Pixel grid','LCD tone'):self.filter_menu.entryconfigure(label,state='normal' if self.filter.get().endswith('lcd') else 'disabled')
        self.phone_menu.entryconfigure(4,label=f'Device profile: {self.profile.get()}...',state=off)
        self.phone_menu.entryconfigure(0,label='Stop' if self.session else 'Start')
        for label in ('Restart','Pause','Power (short press)','Power (long press)','Reset the settings...','Reset everything...'):self.phone_menu.entryconfigure(label,state=on)
        g=bool(self.game)
        if g:
            self.phone_menu.entryconfigure(0,label='Start',state='disabled');self.phone_menu.entryconfigure('Pause',state='normal' if self.playing else 'disabled')
            for label in ('Restart','Power (short press)','Power (long press)','Reset the settings...','Reset everything...'):self.phone_menu.entryconfigure(label,state='disabled')
            for label in ('Open MCU firmware...','Open PPM firmware...','Clear PPM','Recent firmware'):self.file_menu.entryconfigure(label,state='disabled')
            self.phone_menu.entryconfigure(4,state='disabled')
            for label in ('Open card image or game .zip...','Open folder as a card...'):self.card_menu.entryconfigure(label,state='normal' if not self.loading else 'disabled')
        else:self.phone_menu.entryconfigure(0,state='normal')
        for label in ('Read-only','Browse storage...'):self.card_menu.entryconfigure(label,state='disabled' if g else 'normal')
        if g:
            for label in ('New memory card','Remove the MMC','Card ID','Enter or read MMC ID...'):self.card_menu.entryconfigure(label,state='disabled')
        self.options_menu.entryconfigure('Battery',state='disabled' if g else 'normal')
        for label in ('Sync date and time with PC at startup','Temporary phone (nothing is saved)'):self.options_menu.entryconfigure(label,state='disabled' if g else 'normal')
        self.recent_menu.delete(0,'end')
        for mcu,ppm in self.recent:
            self.recent_menu.add_command(label=pathlib.Path(mcu).name+(' + '+pathlib.Path(ppm).name if ppm else ''),command=lambda a=mcu,b=ppm:self.open_recent(a,b))
    def busy_starting(self):return self.state.get()=='Starting phone...'
    def clear_ppm(self):
        if self.session:return
        self.ppm.set('');self.identify()
    def open_recent(self,mcu,ppm):
        if self.session:return
        self.mcu.set(mcu);self.ppm.set(ppm);self.identify()
    def options(self):
        env={'ITERUM_OC':str(self.speed.get()),'ITERUM_RAM':str(self.memory.get())}
        battery=self.battery_command()
        if battery!='battery off':env['ITERUM_BATTERY']=battery[8:]
        if self.network.get():env['ITERUM_ROAMING']=self.network.get()
        if self.imei:env['ITERUM_IMEI']=self.imei
        if self.bt_firmware.get():env['ITERUM_BT_FIRMWARE']='1'
        if self.radio_dsp.get():env['ITERUM_RADIO_DSP']='1'
        if self.timing.get()!='measured':env['ITERUM_TIMING']=self.timing.get()
        if self.temporary.get():env['ITERUM_FRESH']='1'
        adsp=self.adsp_file()
        if adsp:env['ITERUM_ADSP_FIRMWARE']=str(adsp)
        return env
    def battery_command(self):
        level,charging=self.battery.get(),self.charger.get()
        if level=='pc':
            if time.monotonic()-self.host[0]>5 or not self.host[0]:self.host=time.monotonic(),host_power()
            if not self.host[1]:return 'battery off' # a PC without a battery
            level,charging=self.host[1];level=max(10,level) # not so low that the phone would switch off
        if level=='off':return 'battery off'
        return f"battery charge {level} load auto charger {'on' if charging else 'off'}"
    def battery_changed(self):self.save_settings();self.follow_battery()
    def follow_battery(self):
        """Tell a running phone when its battery or charger is another now."""
        if not self.session or self.game:return
        now=self.battery_command()
        if now!=self.battery_sent:self.battery_sent=now;self.control(now)
    def setting(self,live=None):
        # live: command that applies the change to a running phone at once.
        self.save_settings()
        if live:self.control(live)
        elif self.game:self.game_changed()
        elif self.session:self.state.set('Saved. Applies when the phone is next started.')
    def no_reading(self):
        """Nothing to measure: off, paused, or the card is being handled."""
        self.samples=[];self.performance.forget();self.speed_text.set('-');self.fps_text.set('-');self.speed_label.configure(foreground='')
        if self.window:self.window.title('ITERUM Screen')
    def reading(self,ticks,frames):
        """Phone time and frames against the PC's clock, over the last moments."""
        now=time.monotonic()
        if self.samples and now-self.samples[-1][0]>2:self.samples=[]
        self.samples.append((now,ticks,frames))
        while len(self.samples)>2 and now-self.samples[1][0]>=SPAN:self.samples.pop(0)
        start,was,drawn=self.samples[0];span=now-start
        if span<.7:return
        # It is paced to real time; a little over 100 is only catching up.
        speed=min(100,round(100*(ticks-was)/104e6/span))
        self.speed_text.set(f'{speed}% of real speed');self.speed_label.configure(foreground='#1a7f37' if speed>=97 else '#b35900')
        fps=None if frames is None else (frames-drawn)/span
        self.fps_text.set('needs a v0.33 executable' if fps is None else f'{fps:.0f} FPS')
        if self.window:self.window.title(f'ITERUM Screen - {speed}%'+('' if fps is None else f', {fps:.0f} FPS'))
    def speed_changed(self):
        self.setting(f'oc {self.speed.get()}')
        if self.session:self.state.set('CPU speed: '+dict(SPEEDS)[self.speed.get()])
    def stock(self):
        self.speed.set(1);self.memory.set(16);self.battery.set('pc');self.charger.set(False);self.network.set('');self.imei=''
        self.bt_firmware.set(False);self.radio_dsp.set(False);self.timing.set('measured');self.temporary.set(False);self.adsp.set('');self.save_settings()
        self.control('oc 1');self.follow_battery()
        if self.game:self.game_changed();return
        self.state.set('Stock settings restored.'+(' Memory, network, IMEI and experimental changes apply at the next start.' if self.session else ''))
    def save_settings(self):
        data={'device':self.board.get(),'device_firmware':{k:[self.assets.reference(x) for x in pair] for k,pair in self.device_firmware.items()},'last_browse':self.assets.last,'sync_pc_clock':self.sync.get(),'screen_scale':self.scale.get(),'detached_scale':self.detached_scale.get(),'screen_detached':self.detached.get(),'builtin_screen':self.builtin.get(),'screen_on_top':self.on_top.get(),'lcd_filter':self.filter.get(),'lcd_grid':self.grid_level.get(),'lcd_tone':self.tone_level.get(),'cpu_speed':self.speed.get(),'memory_mib':self.memory.get(),
              'battery':self.battery.get(),'charger':self.charger.get(),'roaming':self.network.get(),'imei':self.imei,
              'bluetooth_firmware':self.bt_firmware.get(),'cellular_dsp':self.radio_dsp.get(),'timing':self.timing.get(),'keyboard':self.keyboard.get(),'keys':self.keymap,'sound':self.sound_on.get(),'authentic_speaker':self.authentic_speaker.get(),'volume':self.volume.get(),'adsp_firmware':self.adsp.get() if self.adsp.get()==NO_ADSP else self.assets.reference(self.adsp.get()),
              'card_writable':self.rw.get(),'card_original_id':self.card_search.get(),'cards':{self.assets.reference(k):v for k,v in list(self.cards.items())[-100:]},'recent':[[self.assets.reference(x) for x in pair] for pair in self.recent],'games':self.library.known,'debug_log':self.debug.get()}
        try:
            self.settings.parent.mkdir(parents=True,exist_ok=True)
            self.settings.write_text(json.dumps(data,indent=1))
        except OSError as e:self.state.set('Could not save settings: '+str(e))
    def edit_profile(self):
        name=simpledialog.askstring('Device profile','Each name is a separate phone with its own settings, contacts and saved games.\nLetters, digits, - and _.',initialvalue=self.profile.get(),parent=self)
        if name is None:return
        name=name.strip() or 'default'
        if len(name)>64 or not all(c.isascii() and (c.isalnum() or c in '-_') for c in name):messagebox.showerror('Device profile','Use up to 64 letters, digits, - and _.',parent=self);return
        self.profile.set(name);self.state.set('Device profile: '+name)
    def adsp_file(self):
        """The audio firmware to start with: the N-Gage's own, for its music."""
        if (self.info or {}).get('board')!='nem4' or self.adsp.get()==NO_ADSP:return None
        return self.assets.absolute(self.adsp.get()) or find_adsp(self.mcu.get(),self.info['version'])
    def pick_adsp(self):
        p=self.asset_browse('firmware',title='Audio DSP firmware',filetypes=[('Nokia audio firmware','*.USB *.usb'),('All files','*')])
        if p:self.adsp.set(p);self.setting()
    # Memory card. Its ID belongs to the card, so that is remembered per image.
    def card_key(self,path=None):
        path=self.card.get() if path is None else path
        return str(pathlib.Path(path).resolve()) if path else ''
    def card_entry(self):return self.cards.get(self.card_key(),{})
    def card_settings(self):
        entry=self.card_entry();mode=entry.get('id_mode','auto');cid=entry.get('mmc_id','')
        env={'ITERUM_CARD_MODE':'rw' if self.rw.get() else 'ro','ITERUM_CARD_AUTO_ID':'0' if mode=='generic' else '1',
             'ITERUM_CARD_CID_ENABLED':'1' if mode=='manual' and cid else '0','ITERUM_CARD_RECOVERY':'1' if self.original_id() else '0'}
        if mode=='manual' and cid:env['ITERUM_CARD_CID']=cid
        return env
    def original_id(self):return self.card_search.get() or self.card_entry().get('original_id') is True
    def card_busy(self):
        return bool(self.job or self.opening_browse or self.busy_starting() or (self.manager and self.manager.winfo_exists()))
    def keep_card(self):
        """What is in a running phone, should the change not go through."""
        s=self.session
        if s and self.card_key()==(str(s.card) if s.card else ''):self.before=self.card.get(),self.facts,self.checked,self.rw.get()
    def revert_card(self):
        if self.before:path,self.facts,self.checked,rw=self.before;self.card.set(path);self.rw.set(rw);self.describe_card()
    def remove_card(self):
        if self.card_busy():return
        self.keep_card();self.card.set('');self.change_card()
    def to_ready(self):
        """Whether the card needs its ID and nokia.dat settled first."""
        s=self.card_settings()
        return bool(self.card.get()) and self.readied!=self.card_key() and card_ready.needed(self.card_key(),self.facts) and (self.facts.get('blank') or
            s['ITERUM_CARD_AUTO_ID']=='1' and s['ITERUM_CARD_CID_ENABLED']=='0' and not self.original_id())
    def ready_card(self,then):
        card=self.card_key();entry=self.card_entry();s=self.session;args=(self.board.get(),self.mcu.get(),self.ppm.get() or None)
        self.state.set('Preparing the memory card...')
        def work():return card_ready.prepare(s,card) if s else card_ready.prepare_alone(*args,card)
        def go():self.readied=card;then()
        def done(p):
            if self.card_key()!=card:p.drop();return
            if p.changed and not self.facts.get('blank') and not entry.get('made'):
                answer=messagebox.askyesnocancel('Memory card',f"The original ID of {pathlib.Path(card).name} is not known. The phone checks it against nokia.dat.\n\nYes: be ready at once. ITERUM writes a matching nokia.dat to this image and keeps the original beside it.\nNo: leave the image as it is and calculate the original ID. This can take minutes.",default='yes',parent=self)
                if not answer:
                    p.drop()
                    if answer is None:self.state.set('Phone running' if self.session else 'Phone off');self.revert_card();return
                    self.cards.pop(card,None);self.cards[card]=dict(entry,original_id=True);self.save_settings();then();return
            self.task(p.commit,lambda _:go(),failed)
        def failed(e):
            self.state.set('Phone running' if self.session else 'Phone off');self.revert_card()
            messagebox.showerror('Memory card','The card could not be prepared.\n\n'+str(e),parent=self)
        self.task(work,done,failed)
    def change_card(self):
        """The selected card into a running phone."""
        s=self.session;key=self.card_key()
        if not s or key==(str(s.card) if s.card else ''):return
        search=key and self.facts and self.facts['nokia'] and not self.facts['ecp'] and self.original_id() and not pathlib.Path(key+card_ready.CACHE).is_file()
        if s.board not in QD or search:
            why='The original ID of this card has to be calculated before the phone starts.' if s.board in QD else 'The N-Gage reads its memory card only when it starts.'
            if not messagebox.askyesno('Memory card',why+'\n\nRestart the phone now? Unsaved game progress is lost.',parent=self):self.state.set('Applies when the phone is next started.');return
            self.release_keys();self.state.set('Restarting the phone...')
            self.task(s.close,lambda _:(self.stopped(),self.closing or self.switch()));return
        if self.to_ready():self.ready_card(self.change_card);return
        old=s.card;settings=self.card_settings();view=self.display_settings()
        self.release_keys();self.opening_browse=True;self.state.set('Removing the MMC...' if not key else 'Swapping MMC...' if old else 'Mounting new MMC...')
        def swap():problem=swap_card(s,pathlib.Path(key) if key else None,settings);return problem,self.picture(s,view)
        def done(result):
            self.opening_browse=False;problem,frame=result;self.show(frame)
            if problem:self.card.set('');self.state.set('No card in the phone.');messagebox.showerror('Memory card',problem,parent=self)
            else:self.state.set(('Card in the phone, '+('writable' if s.card_rw else 'read-only')+'.'+self.plain_hint()) if key else 'MMC removed.')
        def failed(e):
            self.opening_browse=False;self.revert_card();self.state.set('Phone running');messagebox.showerror('Memory card',str(e),parent=self)
        self.task(swap,done,failed)
    def task(self,fn,done=None,fail=None):
        """submit(), waiting for its turn."""
        self.when_idle(lambda:self.submit(fn,done,fail))
    def when_idle(self,fn):
        """Run fn now, or right after the work in hand and before the phone
        gets its next turn."""
        if self.busy:self.pending.append(fn)
        else:fn()
    def open_card(self,path,then=None):
        path=self.assets.absolute(path)
        self.keep_card()
        source=pathlib.Path(path)
        folder=source.is_dir();what='folder' if folder else '.zip';title='Folder as a card' if folder else 'Game .zip'
        if not folder and source.suffix.lower()!='.zip':self.card.set(path);self.check_card(then);return
        if not folder and not source.is_file():messagebox.showerror('Game .zip','The file does not exist.',parent=self);return
        parent=source.resolve().parent;out=parent/card_name(source)
        if not os.access(parent,os.W_OK) or parent==source.resolve():
            chosen=filedialog.asksaveasfilename(title='Save the memory card as',defaultextension='.img',initialfile=out.name)
            if not chosen:return
            out=pathlib.Path(chosen)
        elif out.exists():
            self.state.set(f'Comparing the existing card with the {what}...')
            def compared(result):
                changed,ecp=result
                def use():self.card.set(out);self.ours();self.check_card(then)
                if not changed:self.state.set(f'Using the existing card. It matches the {what}.');use();return
                again=messagebox.askyesnocancel(title,f'{out.name} already exists, but {len(changed)} of the files on it differ from the {what}:\n\n'+'\n'.join(changed[:6])+('\n...' if len(changed)>6 else '')+
                    ('\n\nThis is an ECP-protected game, so the card is probably damaged.' if ecp and not folder else '')+f'\n\nCreate the card again from the {what}? Anything saved on it is lost.\nNo keeps using it as it is.',icon='warning',default='yes',parent=self)
                if again:self.create_card(source,out,then)
                elif again is False:use()
                else:self.state.set('No card selected.')
            self.task(lambda:(differences(source,out),card_facts(out)['ecp']),compared,lambda e:messagebox.showerror(title,str(e),parent=self))
            return
        self.create_card(source,out,then)
    def create_card(self,source,out,then=None):
        self.state.set('Creating a memory card...')
        def make():
            info=build_card(source,out)
            for side in ('.iterum-cid',card_ready.CACHE,card_ready.ORIGINAL):pathlib.Path(str(out)+side).unlink(missing_ok=True)
            return info
        def made(info):
            self.card.set(out);self.ours();self.readied=None
            self.state.set(f"Created {out.name}, a {info['mib']} MB card with {info['files']} file{'s'*(info['files']!=1)}."+(f" {info['ignored']} outside the game were left out." if info['ignored'] else ''))
            self.check_card(then)
        def failed(e):
            self.state.set('No card created.');messagebox.showerror('Memory card',str(e),parent=self)
        self.task(make,made,failed)
    def ours(self):
        """A card ITERUM made from a dump, whose nokia.dat it may replace."""
        key=self.card_key();self.cards[key]=dict(self.cards.pop(key,{}),made=True);self.save_settings()
    def check_card(self,then=None):
        path=self.card.get();self.facts=None;self.checked=None
        if not pathlib.Path(path).is_file():
            if self.session:self.revert_card()
            messagebox.showerror('Memory card','The selected card image does not exist.',parent=self);return
        def done(facts):
            if self.card.get()!=path:return
            self.facts=facts;self.checked=self.card_key();self.describe_card()
            if facts['ecp'] and self.rw.get() and messagebox.askyesno('ECP game detected',ECP_WARNING,icon='warning',default='yes',parent=self):
                self.rw.set(False);self.save_settings()
            if then:then()
        self.task(lambda:card_facts(path),done)
    def rw_changed(self):
        if self.rw.get() and self.card.get() and self.checked==self.card_key() and self.facts['ecp'] and messagebox.askyesno('ECP game detected',ECP_WARNING.replace('Enable read-only?','Keep it read-only?'),icon='warning',default='yes',parent=self):
            self.rw.set(False);return
        self.save_settings()
        if self.plain_hint():self.state.set(self.plain_hint().strip())
        self.apply_card()
    def plain_hint(self):
        # Read-only cards are ROM cards to the phone, which it expects to be games.
        plain=not self.rw.get() and self.card.get() and self.checked==self.card_key() and self.facts['files'] is not None and not self.facts['nokia']
        return ' This card has no nokia.dat, so the phone may not accept it as read-only.' if plain else ''
    def id_mode_changed(self):
        mode=self.id_mode.get()
        if mode=='manual' and not self.card_entry().get('mmc_id'):self.card_dialog(manual=True);return
        self.set_card_id(mode,self.card_entry().get('mmc_id',''))
    def set_card_id(self,mode,cid):
        key=self.card_key();new=dict(self.card_entry(),id_mode=mode,mmc_id=cid)
        if self.card_entry()==new:return
        def keep():self.cards.pop(key,None);self.cards[key]=new;self.save_settings();self.apply_card()
        facts=self.facts if self.checked==key else None
        if facts and facts['ecp'] and mode=='generic' and not messagebox.askyesno('Memory card ID',ID_WARNING+'Use a generic ID anyway?',icon='warning',default='no',parent=self):return
        mcu,ppm,board=self.mcu.get(),self.ppm.get(),self.board.get()
        if not(facts and facts['nokia'] and mode=='manual' and pathlib.Path(mcu).is_file()) or (self.session and self.session.card and str(self.session.card)==key):keep();return
        # nokia.dat can tell whether an ID typed in belongs to this card.
        def checked(line):
            if 'WARNING' in line and not messagebox.askyesno('Memory card ID',(ID_WARNING if facts['ecp'] else '')+"The card's nokia.dat does not confirm this MMC ID. Use it anyway?",icon='warning',default='no',parent=self):self.state.set('Card ID not changed.');return
            keep()
        self.task(lambda:CardIdentity().read(board,mcu,ppm or None,key,{'ITERUM_CARD_CID':cid,'ITERUM_CARD_CID_ENABLED':'1'}),checked)
    def apply_card(self):
        """Give a card in a running phone its new settings."""
        s=self.session;settings=self.card_settings()
        if not s or not s.card or s.card_settings==settings:return
        if s.board not in QD:self.state.set('Saved. Applies when the phone is next started.');return
        if self.opening_browse or self.manager or not messagebox.askyesno('Memory card','The phone reads this only when a card is inserted.\n\nTake the card out and put it back now? Close anything using the card first.',parent=self):
            self.state.set('Saved. Applies when the phone is next started.');return
        self.release_keys();self.opening_browse=True;self.state.set('Reinserting the memory card...')
        view=self.display_settings()
        def swap():
            problem=remount(s,settings);return problem,self.picture(s,view)
        def done(result):
            self.opening_browse=False;problem,frame=result;self.show(frame)
            if problem:
                self.state.set('The card is back as it was.');messagebox.showerror('Memory card',problem,parent=self)
            else:self.state.set('Card reinserted: '+('writable' if s.card_rw else 'read-only')+'. ID source: '+card_id_of(s.card_line())[1]+'.'+self.plain_hint())
        def failed(e):
            self.opening_browse=False;self.state.set('Card settings saved. They apply at the next start.')
            messagebox.showerror('Memory card',str(e),parent=self)
        self.task(swap,done,failed)
    def card_dialog(self,manual=False):
        if self.card.get():CardDialog(self,manual)
    def edit_imei(self):
        text=simpledialog.askstring('IMEI','14 or 15 digits. The check digit is calculated.\nLeave empty for the default.'+(f'\n\nFor the N-Gage QD (RH-47) it must start with {RH47_TAC}.' if self.board.get()=='rh47' else ''),initialvalue=self.imei,parent=self)
        if text is None:return
        text=text.strip()
        if text:
            try:r=subprocess.run([str(executable()),'--imei',text],capture_output=True,text=True,**background_process_options())
            except (OSError,StorageError) as e:messagebox.showerror('IMEI',str(e),parent=self);return
            if r.returncode:messagebox.showerror('IMEI',r.stderr.strip() or 'Invalid IMEI',parent=self);return
            text=r.stdout.strip()
            if self.board.get()=='rh47' and not text.startswith(RH47_TAC):messagebox.showerror('IMEI',f'The N-Gage QD (RH-47) starts only with an IMEI of its own model, beginning with {RH47_TAC}.',parent=self);return
        self.imei=text;self.setting()
    def restart(self):
        if self.game:return
        if self.session:self.session.booted=self.session.ticks
        self.control('restart '+('sync' if self.sync.get() else 'nosync'))
    def reset(self,code):
        """As on the real phone: its own code, its own question, its own lock code."""
        s=self.session
        if not s or self.game or self.opening_browse or (self.manager and self.manager.winfo_exists() and self.manager.live_session):return
        text=('The phone formats its own memory. Everything that was not on it when new is lost: contacts, messages, settings, applications and saved games. Memory cards stay.' if code==phone_reset.EVERYTHING
            else "The phone's settings go back to their original values. Contacts, messages, applications and saved games stay.")
        if not messagebox.askokcancel('Reset everything' if code==phone_reset.EVERYTHING else 'Reset the settings',text+f"\n\n{code} will be dialed for you, which closes what is open on the phone. Then answer the phone's question with Yes and enter its lock code: 12345, unless you have changed it.",parent=self):return
        if self.session is not s:return
        self.release_keys();self.paused.set(False);self.opening_browse=True;self.state.set(f'Dialing {code}...');view=self.display_settings()
        def done(frame):self.opening_browse=False;self.show(frame);self.state.set('Phone running')
        def failed(e):
            self.opening_browse=False;self.state.set('Phone running' if s.proc.poll() is None else str(e));messagebox.showerror('Reset',str(e),parent=self)
        self.task(lambda:(phone_reset.dial(s,code),self.picture(s,view))[1],done,failed)
    def toggle_pause(self):
        if self.session and (self.playing or not self.game):self.paused.set(not self.paused.get());self.pause()
    def pause(self):
        self.release_keys();self.no_reading()
        self.state.set('Phone paused' if self.paused.get() else self.playing or 'Phone running')
    def display_settings(self):
        # Read on the Tk thread; the pictures are made on the session's thread.
        scales={self.scale.get()} if self.builtin.get() else set()
        if self.window:scales.add(self.window.scale)
        return self.filter.get(),sorted(scales),self.grid_level.get(),self.tone_level.get()
    def picture(self,session,settings):
        """The untouched frame and its filtered copies by size, of one moment."""
        raw=session.shot();views={};name,scales,grid,tone=settings
        if self.can_filter:
            try:
                for k in scales:views[k]=session.view(name,k,grid,tone)
            except StorageError as e:
                if 'unknown command' not in str(e):raise
                self.can_filter=False # an executable from before v0.26
        return raw,views
    def show(self,result):
        before=(self.frame,self.views);self.frame,self.views=result or (None,{})
        if self.views and before==(self.frame,self.views) and not self.stale:return # nothing moved
        self.stale=False
        if self.builtin.get():
            k=self.scale.get();photo=self.image(k)
            if photo:self.photo=photo;self.screen.configure(image=photo,width=176*k,height=208*k)
            else:self.stale=True
        if self.window:
            photo=self.image(self.window.scale)
            if photo:self.window.picture=photo;self.window.screen.configure(image=photo)
            else:self.stale=True
        if self.frame and not self.can_filter:self.state.set('LCD filters need a v0.26 or later emulator executable. Rebuild it to use them.')
    def image(self,scale):
        if scale in self.views:return tk.PhotoImage(data=self.views[scale],format='PPM')
        if self.views:return None # the size has just changed; its picture is on the way
        plain=tk.PhotoImage(data=self.frame,format='PPM') if self.frame else tk.PhotoImage(width=176,height=208)
        return plain.zoom(scale,scale)
    def display_changed(self):
        self.stale=True;self.save_settings();self.redraw()
    def redraw(self):
        # Also while paused. With the phone off the last picture is unfiltered.
        if not self.session or self.game and not self.playing:self.show((self.frame,{}) if self.frame else None);return
        session=self.session;settings=self.display_settings()
        if not self.paused.get() and not self.manager:return # the next slice shows it
        self.when_idle(lambda:self.session is session and self.submit(lambda:self.picture(session,settings),self.show))
    def toggle_window(self):self.detached.set(not self.detached.get());self.detach()
    def detach(self):
        if self.detached.get():
            if not self.window:self.window=ScreenWindow(self)
        elif self.window:
            self.window.destroy();self.window=None
            self.builtin.set(True) # never leave the phone without a screen
        self.show_builtin()
    def show_builtin(self):
        if self.builtin.get():self.screen.pack(pady=4,before=self.keys)
        else:self.screen.pack_forget()
        self.display_changed()
    def size_window(self):
        if self.window:self.window.set_scale(self.detached_scale.get())
    def full_screen(self):
        if not self.window:self.detached.set(True);self.detach();self.window.update_idletasks()
        self.window.full_screen(not self.window.full)
    def keep_on_top(self):
        if self.window:self.window.attributes('-topmost',self.on_top.get())
        self.save_settings()
    def save_screen(self,original=False):
        if not self.frame:return
        # As displayed means the larger of the screens on show.
        k=max(self.display_settings()[1])
        image=tk.PhotoImage(data=self.frame,format='PPM') if original else self.image(k)
        if not image:return
        path=filedialog.asksaveasfilename(title='Save screenshot',defaultextension='.png',initialfile='iterum.png',filetypes=[('PNG image','*.png')])
        if not path:return
        try:image.write(path,format='png');self.state.set('Screenshot saved.')
        except tk.TclError as e:messagebox.showerror('Screenshot',str(e),parent=self)
    # A record for compatibility research
    def debug_describe(self,info=None,options=None,card=None,rw=False):
        if not LOG.on:return
        LOG.note(f"ITERUM {VERSION} for {platform.system()}, {time.strftime('%Y-%m-%d %H:%M:%S %z')}\nDEVICE {platform.platform()}, {platform.processor() or platform.machine()}, {os.cpu_count()} threads")
        if info:LOG.note(f"FIRMWARE {info['board']}, {info['version']}")
        if options:LOG.note('SETTINGS '+', '.join(f'{k[7:]}={pathlib.Path(v).name if k.endswith("FIRMWARE") else v}' for k,v in sorted(options.items()) if k!='ITERUM_IMEI' and 'CID' not in k))
        if card:LOG.note(f"CARD {pathlib.Path(card).name}, {'R/W' if rw else 'R/O'}")
    def debug_changed(self):
        on=self.debug.get();self.save_settings()
        if on:LOG.set(True);LOG.note('LOG Logging enabled');self.debug_describe({'board':self.info['board'],'version':self.info['version']} if self.info else None)
        def finished(_=None):
            if not on:LOG.note('LOG Logging disabled');LOG.set(False)
            self.state.set('The debug log is '+('on. Tools, Save the debug log puts it into a file.' if on else 'off.'))
        s=self.game.session if self.game else self.session
        if s:self.task(lambda:s.trace(on),finished,finished)
        else:finished()
    def debug_save(self):
        if not LOG.size():messagebox.showinfo('Debug log','The debug log is empty. Turn it on in Tools first, then use the phone.',parent=self);return
        path=filedialog.asksaveasfilename(title='Save the debug log',defaultextension='.txt',initialfile=time.strftime('ITERUM debug log %Y-%m-%d %H%M.txt'),filetypes=[('Text file','*.txt')])
        if not path:return
        try:LOG.save(path);self.state.set('Debug log saved.')
        except OSError as e:messagebox.showerror('Debug log',str(e),parent=self)
    def debug_clear(self):
        try:LOG.clear();self.state.set('The debug log is empty.');self.debug_describe()
        except OSError as e:messagebox.showerror('Debug log',str(e),parent=self)
    def firmware_details(self):
        if not self.info:messagebox.showinfo('Firmware details','Select an MCU firmware file first.',parent=self);return
        i=self.info
        messagebox.showinfo('Firmware details',f"{i['label']}\n\nVersion: {i['version'] or 'not found'}\nDevice: {DEVICES[i['board']]}\nROM check: {i['romcheck']}\n\n{i['detail']}",parent=self)
    def about(self):
        try:doc=readme_document(BASE)
        except OSError as e:
            messagebox.showerror('About ITERUM',f'The bundled README could not be opened: {e}',parent=self);return
        return self.text_window('About ITERUM',doc)
    def text_window(self,title,text):
        w=tk.Toplevel(self);w.title(title);w.transient(self)
        ttk.Button(w,text='OK',command=w.destroy).pack(side='bottom',pady=10)
        bar=ttk.Scrollbar(w);bar.pack(side='right',fill='y')
        t=tk.Text(w,width=78,height=28,wrap='word',padx=12,pady=10,relief='flat',font='TkDefaultFont',yscrollcommand=bar.set);t.pack(fill='both',expand=True);bar.configure(command=t.yview)
        t.tag_configure('point',lmargin2=12)
        t.tag_configure('title',font=('TkDefaultFont',14,'bold'),spacing1=6,spacing3=3)
        t.tag_configure('version',font=('TkDefaultFont',11,'bold'),spacing1=6,spacing3=2)
        t.tag_configure('strong',font=('TkDefaultFont',10,'bold'))
        t.tag_configure('code',font='TkFixedFont')
        t.tag_configure('link',foreground='#0b57d0',underline=True)
        from texts import document_lines,document_spans
        link_number=0
        for line,tag in document_lines(text):
            for value,style,url in document_spans(line,tag):
                if url is not None:
                    link_number+=1;link='url'+str(link_number)
                    t.insert('end',value,(tag,'link',link))
                    t.tag_bind(link,'<Button-1>',lambda _,u=url:webbrowser.open(u))
                    t.tag_bind(link,'<Enter>',lambda _:t.configure(cursor='hand2'))
                    t.tag_bind(link,'<Leave>',lambda _:t.configure(cursor='xterm'))
                else:
                    t.insert('end',value,(tag,style) if style!=tag else tag)
            t.insert('end','\n',tag)
        t.configure(state='disabled');w.bind('<Escape>',lambda _:w.destroy());return w
    def pick(self,var):
        if self.game:
            if var is self.card:self.game_import()
            return
        if self.card_busy() if var is self.card else self.session:return
        if var is self.card:
            p=self.browse_card_file()
            if p:self.open_card(p,self.change_card)
            return
        p=self.asset_browse('firmware',title='Select MCU firmware' if var is self.mcu else 'Select PPM firmware')
        if p:var.set(p);self.identify()
    def identify(self):
        mcu,ppm=self.mcu.get(),self.ppm.get()
        self.info=None;self.firmware_label.configure(foreground='')
        if not mcu:self.firmware.set('No firmware selected');return
        if self.busy:self.when_idle(self.identify);return
        self.firmware.set('Checking...')
        board=self.board.get()
        self.submit(lambda:identify(board,mcu,ppm or None),self.identified,self.not_identified)
    def not_identified(self,e):self.chosen=None;self.firmware.set(str(e))
    def device_chosen(self,board):
        if board==self.board.get():return
        self.board.set(board);self.device_notice();self.save_settings()
        if self.mcu.get():self.chosen=board;self.identify()
    def identified(self,info):
        chosen=self.chosen;self.chosen=None
        if chosen and info['board']!=chosen:
            # A device was picked that the selected firmware is not for: go to
            # what was last used with it, rather than back to the other device.
            mcu,ppm=self.device_firmware.get(chosen,('',''))
            if not pathlib.Path(self.assets.absolute(mcu)).is_file():mcu=ppm=''
            self.mcu.set(mcu);self.ppm.set(ppm);self.identify()
            if not mcu:self.state.set('Select firmware for the '+DEVICES[chosen]+'.')
            return
        if info['board']!=self.board.get():
            self.board.set(info['board']);self.state.set('Device set to '+DEVICES[info['board']]+' to match the firmware.')
        info['detail']='; '.join(x for x in info['detail'].split('; ') if not x.endswith('so that model is used')) or info['label'].lower()
        self.info=info
        if self.state.get().startswith('Select firmware for'):self.state.set('Phone off')
        good=info['label']=='NOKIA GENUINE'
        self.firmware.set(info['label'].capitalize().replace('Nokia genuine','Nokia Genuine')+(', '+info['version'] if info['version'] else '')+'\n'+info['detail'][:1].upper()+info['detail'][1:])
        self.firmware_label.configure(foreground='#1a7f37' if good and info['romcheck']=='pass' else '#b35900')
        self.device_notice()
        if info['board']=='nem4' and info['version'].startswith('V04.17') and self.speed.get()==1 and self.speed_asked!=self.mcu.get():
            self.speed_asked=self.mcu.get();self.after_idle(self.demo_notice)
    def demo_notice(self):
        # Its start-up is so busy that Symbian's view server gives up on an app
        # (ViewSrv 11) and the phone restarts, several times over.
        if messagebox.askyesno('N-Gage shop demo V04.17','At stock speed this shop-demo firmware keeps restarting itself for several minutes before it settles. With a 2x CPU it starts normally.\n\nSet the CPU speed to 2x now?',parent=self):
            self.speed.set(2);self.speed_changed()
    def device_notice(self):
        """Once each time the RH-47 becomes the device, by hand or by firmware."""
        board=self.board.get();new=board!=self.noted;self.noted=board
        if new and board=='rh47':self.after_idle(self.rh47_notice)
    def rh47_notice(self):
        text=f'The N-Gage QD (RH-47) runs only with an IMEI of its own model.\n\nIf you set the IMEI manually, it must start with {RH47_TAC}. With any other, the phone would switch itself off.\n\nWithout an IMEI of your own, ITERUM uses a suitable one.'
        if self.imei and not self.imei.startswith(RH47_TAC):text+=f'\n\nYour saved IMEI, {self.imei}, belongs to another model and will not be used with this device.'
        messagebox.showinfo(DEVICES['rh47'],text,parent=self)
    def submit(self,fn,done=None,fail=None):
        if self.busy:return False
        self.busy=True
        fut=self.executor.submit(fn)
        def check():
            if not fut.done():self.after(2,check);return
            self.busy=False
            try:r=fut.result()
            except Exception as err:
                self.state.set(str(err))
                if fail:fail(err)
                else:messagebox.showerror('ITERUM',str(err),parent=self)
            else:
                if done:done(r)
            while self.pending and not self.busy:self.pending.pop(0)()
        self.after(2,check)
        return True
    def preset_card(self,size=None):
        if self.card_busy():return
        from native_presets import clone,SIZES
        if size is None:size=simpledialog.askinteger('Native MMC preset','Size in MiB: 8, 16, 32, 64 or 128',parent=self)
        if size is None:return
        if size not in SIZES:messagebox.showerror('MMC preset','Select one of the listed capacities.');return
        path=filedialog.asksaveasfilename(title='Save independent MMC image',defaultextension='.img',initialfile=f'{self.board.get()}-{size}MB.img')
        if not path:return
        try:clone(size,path,self.board.get())
        except Exception as e:messagebox.showerror('MMC preset',str(e));return
        self.keep_card();self.card.set(path);self.rw.set(True);self.save_settings();self.state.set('Verified native MMC preset selected.')
        if self.session:self.check_card(self.change_card)
    def switch(self):
        if self.opening_browse or self.game:return
        if self.job:self.job.cancel();return
        if self.busy:self.when_idle(self.switch);return
        if self.manager and self.manager.winfo_exists():
            messagebox.showinfo('ITERUM','Close Browse before starting the phone.');return
        if self.session:
            self.state.set('Stopping phone...')
            self.submit(self.session.close,self.stopped)
        else:
            board=self.board.get()
            args=(self.mcu.get(),self.ppm.get() or None,self.card.get() or None,self.profile.get(),self.sync.get(),self.rw.get())
            if not pathlib.Path(args[0]).is_file() or (args[1] and not pathlib.Path(args[1]).is_file()):messagebox.showerror('ITERUM','Select an MCU file, and a PPM file unless the languages are built into the MCU.');return
            card=args[2]
            if card and (card.lower().endswith('.zip') or pathlib.Path(card).is_dir()):self.open_card(card,self.switch);return
            if card and self.checked!=self.card_key():self.check_card(self.switch);return
            if card and self.to_ready():self.ready_card(self.switch);return
            options=self.options();args=args[:5]+(self.rw.get(),)
            settings=self.card_settings() if card else {};options.update(settings)
            # Only a card with nokia.dat and no ECP data can need a long search.
            # Do it before the phone starts, where it can be followed and stopped.
            search=card and self.original_id() and self.facts['nokia'] and not self.facts['ecp'] and settings['ITERUM_CARD_AUTO_ID']=='1' and settings['ITERUM_CARD_CID_ENABLED']=='0'
            job=self.job=CardIdentity() if search else None
            self.state.set('Starting phone...');other_imei=[]
            if job:self.power.configure(text='Cancel');self.follow(job,"Calculating the card's original ID")
            def start():
                info=identify(board,args[0],args[1])
                # An IMEI names a model. RH-47 firmware switches off with another's.
                if info['board']=='rh47' and not options.get('ITERUM_IMEI',RH47_TAC).startswith(RH47_TAC):del options['ITERUM_IMEI'];other_imei.append(True)
                if job:
                    try:job.read(info['board'],args[0],args[1],card,settings)
                    except StorageError as e:raise CardIDError(str(e))
                self.debug_describe(info,options,card,args[5]);return info,CoreSession(info['board'],*args,options=options)
            def started(result):
                info,s=result;self.identified(info);self.job=None;s.card_settings=settings
                self.session=s;self.lock(True);self.keys_in.reset();self.battery_sent='battery '+options['ITERUM_BATTERY'] if 'ITERUM_BATTERY' in options else 'battery off';self.focus_set()
                self.power.configure(text='Stop phone');self.state.set('Phone running'+('. The saved IMEI belongs to another model and is not used.' if other_imei else ''))
                if card and self.facts['ecp'] and 'may be required' in s.card_line():self.state.set('Phone running. This firmware could not fully confirm the card ID. If the game fails, enter its MMC ID.')
                pair=[self.assets.reference(args[0]),self.assets.reference(args[1])];self.device_firmware[info['board']]=pair;self.recent=([pair]+[r for r in self.recent if r!=pair])[:6];self.save_settings()
                self.start_sound()
            def failed(e):
                self.job=None;self.power.configure(text='Start phone');self.state.set('Phone off')
                if job and job.cancelled:return
                if self.unlock(e):self.switch();return
                if not isinstance(e,CardIDError):messagebox.showerror('ITERUM',str(e),parent=self);return
                if messagebox.askyesno('Memory card ID','The card ID could not be found from nokia.dat:\n'+str(e)+'\n\nYou can enter it under Card, Enter or read MMC ID. Start with a generic ID instead? The game may refuse to run.',parent=self):
                    self.set_card_id('generic',self.card_entry().get('mmc_id',''));self.switch()
            self.submit(start,started,failed)
    def unlock(self,problem):
        """A phone or card that is marked as in use since the PC or ITERUM went down. True: try again."""
        found=re.search(r'already in use \(or stale lock\): (.+\.lock)\s*$',str(problem))
        if not found or self.closing:return False
        what='card' if found[1].endswith('.iterum-card.lock') else 'phone'
        if not messagebox.askyesno('ITERUM',f'This {what} is still marked as in use. That happens when the PC or ITERUM was shut down unexpectedly.\n\nIs no other ITERUM window open? Then choose Yes to use the {what} now.',icon='warning',default='no',parent=self):return False
        try:os.rmdir(found[1]);return True
        except OSError as e:messagebox.showerror('ITERUM',str(e),parent=self);return False
    def follow(self,job,what):
        if self.job is not job or job.cancelled:return
        if job.progress:self.state.set(what+': '+job.progress)
        self.after(250,lambda:self.follow(job,what))
    def stopped(self,_=None):
        self.session=None;self.no_reading();self.lock(False);self.release_keys();self.keys_in.reset();self.stop_sound();self.paused.set(False);self.power.configure(text='Start phone');self.state.set('Phone off')
        if self.stale:self.show((self.frame,{})) # changed after the last slice
        if self.manager:self.manager.destroy();self.manager=None
        if self.closing:self.destroy()
    def close(self):
        if self.closing and self.game:return
        if self.game:
            if self.playing and not self.game_ask_exit():return
            self.closing=True;self.game_end(lambda:self.after(60,self.destroy));return
        if self.job:self.job.cancel()
        if self.busy and not self.opening_browse:self.when_idle(self.close);return
        if self.opening_browse:self.after(150,self.close);return
        if self.manager and self.manager.winfo_exists():
            self.closing=True;self.manager.close();return
        self.closing=True
        if self.session:self.switch()
        else:self.destroy()
    def control(self,cmd):
        if self.opening_browse or (self.manager and self.manager.winfo_exists() and self.manager.live_session):return
        if self.session:
            self.task(lambda:self.session.command(cmd) if self.session else None)
    def poll_phone(self):
        """One slice of the phone, in step with the clock. While its picture is
        drawn here the next slice already runs on the session's thread."""
        if self.closing and not self.session:return
        if self.session and self.busy or self.pending:self.after(3,self.poll_phone);return
        if not self.session or self.paused.get() or self.closing or self.opening_browse or (self.manager and self.manager.winfo_exists() and self.manager.live_session) or self.game and (not self.playing or self.game_hold):
            if self.samples:self.no_reading()
            self.after(30,self.poll_phone);return
        now=time.monotonic();early=self.due-now
        if early>.002:self.after(max(1,int(early*1000)),self.poll_phone);return
        if early<-.1:self.due=now # too slow, or was paused: do not try to catch up
        self.due+=SLICE
        s=self.session;settings=self.display_settings();sound=self.player is not None;game=self.game;state=['show']
        # When this PC cannot keep up, spend the time on the phone, not on drawing.
        draw=early>-SLICE or now-self.drawn>.05
        if draw:self.drawn=now
        measure=not self.samples or now-self.samples[-1][0]>=SAMPLE
        def update():
            self.keys_in.feed(s.command,s.ticks)
            ticks=int(SLICE*104000000);began=time.perf_counter();s.run(ticks);s.ticks+=ticks;self.performance.slice(time.perf_counter()-began) if LOG.on else None
            frames=None
            if measure and self.count_frames:
                try:
                    counters=s.counters();frames=counters[1]
                    if LOG.on:self.performance.reading(counters)
                except StorageError as e:
                    if 'unknown command' not in str(e):raise
                    self.count_frames=False # an executable from before v0.33
            picture=self.picture(s,settings) if draw else None
            if game:state[0]=game.step(picture[0] if picture else s.shot(),SLICE)
            return (s.sound() if sound else None),picture if state[0]=='show' else None,(s.ticks,frames) if measure else None
        def done(result):
            pcm,frame,measured=result
            if game and (self.game is not game or not self.playing):self.poll_phone();return
            if state[0]=='over':self.game_finish();self.poll_phone();return # the game has ended
            if state[0]=='hide' and self.frame:self.show(None)
            if measured and self.session is s and not self.paused.get():self.reading(*measured)
            if self.player:
                if pcm:self.player.add(pcm)
                if self.player.error:
                    self.state.set('No sound: '+self.player.error);self.stop_sound()
            self.follow_battery();self.poll_phone()
            if frame:
                try:self.show(frame)
                except tk.TclError:pass
        def failed(e):
            if game:self.game_failed(e);self.after(30,self.poll_phone);return
            if sound and 'unknown command sound' in str(e): # an executable from before v0.29
                self.stop_sound();self.state.set('Sound needs a v0.29 or later emulator executable.')
            else:
                self.state.set(str(e))
                if s.proc.poll() is not None:
                    try:s.close()
                    except StorageError as problem:self.state.set(str(problem))
                    self.stopped()
            self.after(30,self.poll_phone)
        if not self.submit(update,done,failed):self.after(3,self.poll_phone)
    def open_manager(self):
        if self.game:return
        if self.manager and self.manager.winfo_exists():self.manager.lift();return
        if self.opening_browse:return
        if self.session:
            session=self.session
            if session.board not in QD or not session.card:
                messagebox.showinfo('Browse','Stop the phone first. Only the N-Gage QD can open its memory card while running.',parent=self);return
            self.opening_browse=True
            self.state.set('QD: requesting safe MMC removal...')
            settings=self.display_settings()
            def detach():
                safe_eject(session)
                return self.picture(session,settings),card_status(session)[4]
            def done(result):
                frame,writeprotected=result
                self.opening_browse=False
                try:self.show(frame)
                except tk.TclError:pass
                self.state.set('QD: MMC removed for Browse')
                self.manager=Manager(self,BrowseClient(MMCClient(session.card,writeprotected or not session.card_rw)),live_session=session)
            def fail(e):
                self.opening_browse=False;self.state.set(str(e))
                messagebox.showerror('QD Browse',str(e),parent=self)
            def submit_when_idle():
                if self.session is not session:self.opening_browse=False;return
                self.submit(detach,done,fail)
            self.release_keys();self.when_idle(submit_when_idle);return
        card=self.card.get()
        if card and not pathlib.Path(card).is_file():
            messagebox.showerror('Browse','Selected MMC image does not exist.');return
        mmc=MMCClient(card,not self.rw.get()) if card else None
        self.manager=Manager(self,BrowseClient(mmc))

class CardIDError(StorageError):pass

class CardDialog(tk.Toplevel):
    """Where the card's ID comes from, with a field to enter it."""
    def __init__(self,launcher,manual=False):
        super().__init__(launcher);self.launcher=launcher;self.job=None;self.key=launcher.card_key()
        self.title('Memory card ID');self.resizable(False,False);self.transient(launcher)
        entry=launcher.card_entry();self.mode=tk.StringVar(value='manual' if manual else entry.get('id_mode','auto'))
        self.cid=tk.StringVar(value=self.spaced(entry.get('mmc_id','')));self.result=tk.StringVar()
        body=ttk.Frame(self,padding=12);body.pack()
        ttk.Label(body,text=pathlib.Path(launcher.card.get()).name,wraplength=430).pack(anchor='w',pady=(0,8))
        ttk.Radiobutton(body,text='Automatic: read it from the ECP data or nokia.dat on the card',variable=self.mode,value='auto').pack(anchor='w')
        ttk.Radiobutton(body,text='Use this MMC ID:',variable=self.mode,value='manual').pack(anchor='w')
        self.field=ttk.Entry(body,textvariable=self.cid,width=52,font='TkFixedFont');self.field.pack(anchor='w',padx=(22,0),pady=2)
        self.field.bind('<Key>',lambda _:self.mode.set('manual'))
        ttk.Radiobutton(body,text='Generic: an ordinary memory card, not a game card',variable=self.mode,value='generic').pack(anchor='w')
        row=ttk.Frame(body);row.pack(fill='x',pady=(10,4))
        self.button=ttk.Button(row,text='Read ID from card',command=self.read);self.button.pack(side='left')
        ttk.Button(row,text='Cancel',command=self.close).pack(side='right')
        ttk.Button(row,text='OK',command=self.accept).pack(side='right',padx=4)
        ttk.Label(body,textvariable=self.result,wraplength=430,justify='left').pack(anchor='w')
        self.protocol('WM_DELETE_WINDOW',self.close);self.bind('<Escape>',lambda _:self.close());self.bind('<Return>',lambda _:self.accept())
        if manual:self.field.focus_set()
    @staticmethod
    def spaced(cid):return ' '.join(cid[i:i+2] for i in range(0,len(cid),2))
    def found(self,line):
        self.stop();cid,source=card_id_of(line)
        self.result.set(f'{self.spaced(cid)}\nSource: {source}.\nAs written in dump names: {format_mmc_id(cid)}')
        if not source.startswith('generic'):self.cid.set(self.spaced(cid))
    def stop(self):
        self.job=None
        if self.winfo_exists():self.button.configure(text='Read ID from card')
    def read(self):
        a=self.launcher
        if self.job:self.job.cancel();return
        if a.session and a.session.card and str(a.session.card)==self.key and a.session.card_line():
            self.found(a.session.card_line());return
        mcu,ppm=a.mcu.get(),a.ppm.get()
        if not pathlib.Path(mcu).is_file():self.result.set('Select the phone firmware first. Its key table is needed to read the ID.');return
        job=self.job=CardIdentity();self.button.configure(text='Stop');self.result.set('Reading the card...')
        settings={'ITERUM_CARD_RECOVERY':'1'};board=a.board.get()
        def done(line):
            if self.winfo_exists():self.found(line)
        def failed(e):
            if self.winfo_exists():self.stop();self.result.set('No ID found. '+str(e))
        def follow():
            if self.job is not job or not self.winfo_exists():return
            if job.progress:self.result.set('Searching from nokia.dat: '+job.progress)
            self.after(250,follow)
        follow();a.task(lambda:job.read(board,mcu,ppm or None,self.key,settings),done,failed)
    def accept(self):
        try:cid=parse_mmc_id(self.cid.get()) if self.cid.get().strip() else ''
        except ValueError as e:
            if self.mode.get()=='manual':self.result.set(str(e));return
            cid=self.launcher.card_entry().get('mmc_id','')
        if self.mode.get()=='manual' and not cid:self.result.set('Enter the MMC ID first.');return
        mode=self.mode.get();same=self.launcher.card_key()==self.key;self.close()
        if same:self.launcher.set_card_id(mode,cid)
    def close(self):
        if self.job:self.job.cancel()
        self.destroy()

class KeyDialog(tk.Toplevel):
    """Which PC keys press which phone keys."""
    def __init__(self,launcher):
        super().__init__(launcher);self.launcher=launcher;self.title('Key mapping');self.resizable(False,False);self.transient(launcher)
        self.keymap={k:list(v) for k,v in launcher.keymap.items()};self.waiting=None;self.slots={}
        body=ttk.Frame(self,padding=12);body.pack()
        half=(len(PHONE_KEYS)+1)//2
        for i,(name,label) in enumerate(PHONE_KEYS):
            row,col=i%half+1,i//half*4
            ttk.Label(body,text=label).grid(row=row,column=col,sticky='w',padx=(0 if not col else 18,6))
            for n in range(SLOTS):
                b=self.slots[name,n]=ttk.Button(body,width=11,takefocus=False,command=lambda s=(name,n):self.choose(s));b.grid(row=row,column=col+1+n,padx=1,pady=1)
                b.bind('<Button-3>',lambda _,s=(name,n):self.assign(s,None))
        for col in (0,4):ttk.Label(body,text='Phone key').grid(row=0,column=col,sticky='w',padx=(0 if not col else 18,6));ttk.Label(body,text='PC keys').grid(row=0,column=col+1,columnspan=2)
        self.note=tk.StringVar();ttk.Label(body,textvariable=self.note,wraplength=520).grid(row=half+1,column=0,columnspan=8,sticky='w',pady=8)
        row=ttk.Frame(body);row.grid(row=half+2,column=0,columnspan=8,sticky='ew')
        ttk.Button(row,text='Defaults',takefocus=False,command=self.defaults).pack(side='left')
        ttk.Button(row,text='Cancel',takefocus=False,command=self.destroy).pack(side='right')
        ttk.Button(row,text='OK',takefocus=False,command=self.accept).pack(side='right',padx=4)
        self.bind('<KeyPress>',self.key);self.fill();self.hint();self.focus_set()
    def hint(self):self.note.set('Click a PC key to change it, right-click to clear it. The number pad works as the matching main keys unless it is assigned here.')
    def fill(self):
        for (name,n),b in self.slots.items():
            keys=self.keymap[name];b.configure(text='Press a key...' if self.waiting==(name,n) else key_label(keys[n]) if n<len(keys) else '')
    def choose(self,slot):self.waiting=slot;self.fill();self.note.set('Press the PC key to use. Escape cancels.');self.focus_set()
    def key(self,event):
        if event.keysym=='Escape':
            if self.waiting:self.waiting=None;self.fill();self.hint()
            else:self.destroy()
            return 'break'
        if not self.waiting:return
        key=key_id(event.keysym)
        if key in RESERVED:self.note.set(key_label(key)+' is used by ITERUM itself. Press another key.')
        elif key and key!='??':self.assign(self.waiting,key)
        return 'break'
    def assign(self,slot,key):
        name,n=slot;self.waiting=None;self.hint();keys=self.keymap[name]
        if n<len(keys):keys.pop(n)
        if key:
            for other,label in PHONE_KEYS: # a PC key presses one phone key
                if key in self.keymap[other]:
                    self.keymap[other].remove(key)
                    if other!=name:self.note.set(f'{key_label(key)} was assigned to {label} before.')
            keys.insert(min(n,len(keys)),key)
        self.fill()
    def defaults(self):self.keymap={k:list(v) for k,v in DEFAULTS.items()};self.waiting=None;self.fill();self.hint()
    def accept(self):self.launcher.release_keys('pc');self.launcher.keymap=self.keymap;self.launcher.save_settings();self.destroy()

class ScreenWindow(tk.Toplevel):
    """The phone's screen on its own. Always a whole multiple of 176 x 208, the
    largest that fits the window, so that the pixels and the LCD grid stay even."""
    def __init__(self,launcher):
        super().__init__(launcher,bg='black')
        self.launcher=launcher;self.full=False;self.pending=None;self.picture=None
        self.title('ITERUM Screen');self.minsize(176,208)
        self.screen=tk.Label(self,bg='black',bd=0,highlightthickness=0);self.screen.place(relx=.5,rely=.5,anchor='center')
        self.scale=launcher.detached_scale.get();self.geometry(f'{176*self.scale}x{208*self.scale}')
        self.attributes('-topmost',launcher.on_top.get())
        self.protocol('WM_DELETE_WINDOW',self.dock)
        self.bind('<Configure>',self.resized)
        self.bind('<Double-1>',lambda _:self.full_screen(not self.full))
        self.bind('<Escape>',lambda _:self.full_screen(False))
        launcher.bind_keys(self);self.focus_set()
    def dock(self):self.launcher.detached.set(False);self.launcher.detach()
    def set_scale(self,k):
        if self.full:self.full_screen(False)
        self.geometry(f'{176*k}x{208*k}')
    def full_screen(self,on):
        if on!=self.full:self.full=on;self.attributes('-fullscreen',on)
    def resized(self,event):
        if event.widget is not self or not self.winfo_ismapped():return
        k=max(1,min(8,event.width//176,event.height//208))
        if k==self.scale:return
        self.scale=k
        if not self.full:self.launcher.detached_scale.set(k)
        if self.pending:self.after_cancel(self.pending)
        self.pending=self.after(60,self.settled)
    def settled(self):self.pending=None;self.launcher.display_changed()

class Pane(ttk.Frame):
    def __init__(self,owner,drive):
        super().__init__(owner.body,padding=4)
        self.manager=owner;self.path=tk.StringVar(value=drive+':\\');self.space=tk.StringVar()
        row=ttk.Frame(self);row.pack(fill='x')
        ttk.Button(row,text='Up',command=self.up).pack(side='left')
        ttk.Entry(row,textvariable=self.path).pack(side='left',fill='x',expand=True)
        ttk.Button(row,text='Go',command=lambda:owner.refresh(self)).pack(side='left')
        self.tree=ttk.Treeview(self,columns=('size',),show='tree headings',selectmode='browse',height=15)
        self.tree.heading('#0',text=drive+': files and folders');self.tree.heading('size',text='Bytes')
        self.tree.column('#0',width=220);self.tree.column('size',width=80,anchor='e')
        self.tree.pack(fill='both',expand=True)
        ttk.Label(self,textvariable=self.space).pack(anchor='w')
        self.entries={};self.loaded_path=None
        self.tree.bind('<FocusIn>',lambda _:owner.activate(self))
        self.tree.bind('<<TreeviewSelect>>',lambda _:owner.activate(self))
        self.tree.bind('<Double-1>',self.enter)
    def selected(self):
        sel=self.tree.selection()
        if self.loaded_path!=self.path.get():raise StorageError('Press Go to load the current path before selecting a file.')
        if not sel:raise StorageError('Select a file or folder.')
        e=self.entries[sel[0]]
        return join(self.path.get(),e.name),e
    def up(self):
        try:self.path.set(parent(self.path.get()));self.manager.refresh(self)
        except Exception as e:messagebox.showerror('Storage Manager',str(e))
    def enter(self,_):
        try:p,e=self.selected()
        except StorageError:return
        if e.directory:self.path.set(p);self.manager.refresh(self)
    def fill(self,result):
        entries,vol=result
        self.loaded_path=self.path.get()
        self.tree.delete(*self.tree.get_children());self.entries={}
        for e in sorted(entries,key=lambda v:(not v.directory,v.name.casefold())):
            k=self.tree.insert('','end',text=('[Folder] ' if e.directory else '')+e.name,values=('' if e.directory else f'{e.size:,}',))
            self.entries[k]=e
        self.space.set(f'{vol[1]:,} bytes free of {vol[0]:,}')
class Manager(tk.Toplevel):
    def __init__(self,launcher,client,live_session=None):
        super().__init__(launcher);self.launcher=launcher;self.client=client;self.maintenance=None;self.closed=False;self.live_session=live_session
        self.title('ITERUM Browse'+(' - QD MMC' if self.live_session else ''));self.geometry('865x510')
        self.body=ttk.Frame(self);self.body.pack(fill='both',expand=True)
        self.left=None if self.live_session else Pane(self,'C');self.right=Pane(self,'E')
        if self.left:self.left.pack(side='left',fill='both',expand=True)
        self.right.pack(side='left',fill='both',expand=True)
        self.active=self.right
        self.status=tk.StringVar(value='Active pane: E:')
        ttk.Label(self,textvariable=self.status).pack(fill='x',padx=7)
        bar=ttk.Frame(self,padding=6);bar.pack(fill='x')
        actions=[('Refresh',lambda:self.refresh()),('Paste from PC',self.paste),('Import file',lambda:self.do_import(False)),('Import folder',lambda:self.do_import(True)),('Export',self.export),('Rename',self.rename),('Delete',self.delete),('New folder',self.mkdir)]
        if self.live_session:actions.append(('Close and reinsert MMC',self.close))
        else:actions.extend([('Connect C:',self.connect),('Copy across',lambda:self.transfer(False)),('Move across',lambda:self.transfer(True))])
        for i,(label,action) in enumerate(actions):
            ttk.Button(bar,text=label,command=lambda f=action:self.guard(f)).grid(row=i//6,column=i%6,sticky='ew',padx=1,pady=1)
        self.bind('<Control-v>',lambda _:self.guard(self.paste))
        self.protocol('WM_DELETE_WINDOW',self.close)
        self.after(100,self.refresh)
    def connect(self):
        if self.maintenance:return
        a=self.launcher
        args=(a.board.get(),a.mcu.get(),a.ppm.get() or None,a.profile.get())
        if not pathlib.Path(args[1]).is_file() or (args[2] and not pathlib.Path(args[2]).is_file()):
            messagebox.showerror('Browse','Select the phone firmware first.',parent=self);return
        self.status.set('Starting native C: maintenance session. This may take a minute...')
        def done(s):
            self.maintenance=s;self.client.phone=StorageClient(s)
            self.status.set('C: connected. No helper installed on internal storage.')
            self.refresh()
        options={k:v for k,v in a.options().items() if k not in ('ITERUM_FRESH','ITERUM_TIMING','ITERUM_BATTERY')};options['ITERUM_OC']='1' # the scripted menu navigation expects stock speed
        self.work(lambda:start_maintenance(*args,options=options),done)
    def close(self):
        if self.launcher.busy:self.after(100,self.close);return
        if self.closed:return
        self.closed=True
        def finish(_=None):
            self.launcher.manager=None
            self.destroy()
            if self.launcher.closing:self.launcher.after(10,self.launcher.close)
        if self.live_session:
            self.status.set('Reinserting MMC and waiting for firmware...')
            def ok(_):
                self.launcher.state.set('QD: MMC reinserted')
                finish()
            def error(e):
                self.closed=False;self.launcher.closing=False
                self.status.set(str(e));messagebox.showerror('QD Browse','Reinsertion failed. Correct the issue and close Browse again.\n'+str(e),parent=self)
            self.launcher.submit(lambda:reinsert(self.live_session),ok,error)
            return
        if self.maintenance:
            self.status.set('Closing temporary native service...')
            def fail(e):
                self.closed=False
                messagebox.showerror('Browse',str(e),parent=self)
                finish()
            self.launcher.submit(lambda:close_maintenance(self.maintenance),finish,fail)
        else:finish()
    def paste(self):
        import os,urllib.parse
        paths=[]
        if os.name=='nt':
            import ctypes
            u=ctypes.windll.user32; sh=ctypes.windll.shell32
            from ctypes import wintypes
            u.GetClipboardData.restype=wintypes.HANDLE
            sh.DragQueryFileW.argtypes=[wintypes.HANDLE,wintypes.UINT,wintypes.LPWSTR,wintypes.UINT]
            if u.OpenClipboard(None):
                try:
                    h=u.GetClipboardData(15)
                    if h:
                        for i in range(sh.DragQueryFileW(h,0xffffffff,None,0)):
                            n=sh.DragQueryFileW(h,i,None,0);buf=ctypes.create_unicode_buffer(n+1)
                            sh.DragQueryFileW(h,i,buf,n+1);paths.append(buf.value)
                finally:u.CloseClipboard()
        if not paths:
            try:
                for line in self.clipboard_get(type='text/uri-list').splitlines():
                    u=urllib.parse.urlparse(line)
                    if u.scheme=='file' and u.netloc in ('','localhost'):paths.append(urllib.parse.unquote(u.path))
            except tk.TclError:
                try:paths=[x.strip().strip('"') for x in self.clipboard_get().splitlines() if pathlib.Path(x.strip().strip('"')).exists()]
                except tk.TclError:pass
        if not paths:messagebox.showinfo('Paste','Copy files or folders in Explorer, or use Import file / Import folder.',parent=self);return
        folder=self.active.path.get()
        def task():
            for path in paths:
                source=pathlib.Path(path)
                self.client.upload(source,join(folder,source.name))
        self.work(task)
    def activate(self,pane):self.active=pane;self.status.set('Active pane: '+pane.path.get())
    def guard(self,fn):
        if self.launcher.busy:self.after(75,lambda:self.guard(fn));return
        try:fn()
        except Exception as e:messagebox.showerror('Storage Manager',str(e),parent=self)
    def work(self,fn,done=None):
        self.status.set('Working...')
        def ok(result):
            if not self.winfo_exists():return
            self.status.set('Completed.')
            if done:done(result)
            else:self.refresh()
        def error(e):
            if self.winfo_exists():
                self.status.set(str(e));messagebox.showerror('Storage Manager',str(e),parent=self)
        if not self.launcher.submit(fn,ok,error):self.status.set('Phone busy. Try again.')
    def refresh(self,pane=None):
        panes=[pane] if pane else [p for p in (self.left,self.right) if p is not None];paths=[p.path.get() for p in panes]
        def task():
            data=[]
            for path in paths:
                try:data.append((self.client.list(path),self.client.volume(path)))
                except (StorageError,ValueError,OSError) as e:data.append(str(e))
            return data
        def done(data):
            for p,x,path in zip(panes,data,paths):
                if p.path.get()!=path:continue
                if isinstance(x,str):
                    p.tree.delete(*p.tree.get_children());p.entries={};p.loaded_path=None;p.space.set(x)
                else:p.fill(x)
        self.work(task,done)
    def do_import(self,folder):
        src=filedialog.askdirectory(parent=self) if folder else filedialog.askopenfilename(parent=self)
        if src:
            dst=join(self.active.path.get(),pathlib.Path(src).name)
            self.work(lambda:self.client.upload(src,dst))
    def export(self):
        src,e=self.active.selected();where=filedialog.askdirectory(parent=self)
        if where:self.work(lambda:self.client.download(src,pathlib.Path(where)/e.name,e))
    def transfer(self,move):
        src,e=self.active.selected();other=self.right if self.active==self.left else self.left
        dst=join(other.path.get(),e.name)
        self.work(lambda:(self.client.move if move else self.client.copy)(src,dst,e))
    def rename(self):
        src,e=self.active.selected();name=simpledialog.askstring('Rename','New name:',initialvalue=e.name,parent=self)
        if name:self.work(lambda:self.client.rename(src,join(parent(src),name)))
    def delete(self):
        src,e=self.active.selected()
        if messagebox.askyesno('Delete',f'Permanently delete {src}'+(' and all its contents?' if e.directory else '?'),parent=self):
            self.work(lambda:self.client.delete(src,e))
    def mkdir(self):
        name=simpledialog.askstring('New folder','Folder name:',parent=self)
        if name:
            path=join(self.active.path.get(),name)
            self.work(lambda:self.client.mkdir(path))
if __name__=='__main__':Launcher().mainloop()
