"""Game Mode: the window's list of games, and what goes on behind it. The normal
window and its phone are untouched by it; it is a mode of its own that is off
until it is chosen. Same phone, same saved games: see game_phone."""
import os
import pathlib
import re
import shutil
import time
import tkinter as tk
from tkinter import ttk,filedialog,messagebox,simpledialog
from tkinter import font as tkfont
import card_ready
from game_card import build_card,card_facts,card_name
from game_phone import GamePhone,BOARD,VERSION
from storage_client import CoreSession,StorageError

BACK='#10181f';ROW='#1c2832';RAISED='#2b3a48';OVER='#344656';RED='#9e3037';REDDER='#b53a42';TEXT='#f2f0ea';QUIET='#93a0ab';AMBER='#f5b659'
WIDTH=300;GAP=5
ABOUT="""Your games, instantly.

Game Mode turns ITERUM into a pure gaming machine. Pick a game and it starts: no start-up sequence, no home screen, no phone menus. Leave it, and you are back at your games, ready for the next one.

Powered by FastBoot™ technology

FastBoot™ was developed by RazvanG specifically for Project ITERUM. Instead of booting the phone, it restores a saved state of a complete N-Gage QD that is already up and running: processor, memory, flash and every chip, bit for bit, in a fraction of a second. It then sets the running clock to this PC's time, inserts the game's MMC and hands you the screen at the game's first picture.

It is not a shortcut around the hardware. The same low-level emulation runs underneath, at full accuracy. Only the waiting is gone.

It is one phone in both modes. Games saved in Game Mode are on the phone when you turn it off, and the other way round. Each time you turn it on after using the phone, it starts once out of sight. From then on every launch is instant."""
RESERVED={'con','prn','aux','nul',*(f'{d}{n}' for d in('com','lpt') for n in range(1,10))}

def bad_name(name):
    """Why a game cannot have this name on this or another computer, or None."""
    if not name:return 'Enter a name.'
    if re.search(r'[<>:"/\\|?*\x00-\x1f]',name):return 'A name cannot contain any of these: < > : " / \\ | ? *'
    if name.startswith('.') or name.endswith('.') or name.split('.')[0].strip().lower() in RESERVED:return 'This name cannot be used.'
    if len(name.encode('utf8'))>180:return 'This name is too long.'

class Library:
    """The imported cards: images of ITERUM's own in one folder, with what belongs to each beside it."""
    def __init__(self,folder,known):
        self.folder=pathlib.Path(folder);self.known=known # name: {'rw':..,'facts':{...},'stamp':[size,time]}
    def names(self):
        try:return sorted((p.stem for p in self.folder.iterdir() if p.suffix.lower()=='.img' and p.is_file()),key=str.casefold)
        except OSError:return []
    def path(self,name):return self.folder/(name+'.img')
    def writable(self,name):return self.known.get(name,{}).get('rw') is True
    def set_writable(self,name,on):self.known.setdefault(name,{})['rw']=on
    def facts(self,name):
        """What is on the card; looked at again only when the phone has written to it."""
        entry=self.known.setdefault(name,{});st=self.path(name).stat();stamp=[st.st_size,st.st_mtime_ns]
        if entry.get('stamp')!=stamp or not isinstance(entry.get('facts'),dict):
            f=card_facts(self.path(name));entry['facts']={k:f.get(k) for k in ('mib','ecp','nokia','blank')};entry['stamp']=stamp
        return entry['facts']
    def about(self,name):
        try:f=self.facts(name);text=f"{f['mib']} MB, "+('ECP game' if f['ecp'] else 'non-ECP game' if f['nokia'] else 'ordinary card')
        except (OSError,StorageError,ValueError):text='unreadable'
        return text+(', R/W' if self.writable(name) else ', R/O')
    def free(self,name):
        taken={n.casefold() for n in self.names()};n=name;i=2
        while n.casefold() in taken:n=f'{name} {i}';i+=1
        return n
    def beside(self,name):
        start=name+'.img.'
        return [p for p in self.folder.iterdir() if p.name.startswith(start)]
    def add(self,source):
        """A copy of a card image, or a card made from a .zip or folder. Games are read-only, as they left the factory."""
        source=pathlib.Path(source);self.folder.mkdir(parents=True,exist_ok=True)
        name=self.free(card_name(source).removesuffix('.img'));out=self.path(name)
        try:
            if source.is_dir() or source.suffix.lower()=='.zip':build_card(source,out)
            else:
                card_facts(source);part=out.with_name(out.name+'.part')
                try:shutil.copyfile(source,part);os.replace(part,out)
                finally:part.unlink(missing_ok=True)
            self.known[name]={};f=self.facts(name)
        except BaseException:out.unlink(missing_ok=True);self.known.pop(name,None);raise
        self.set_writable(name,not(f['ecp'] or f['nokia']));return name
    def rename(self,name,new):
        others=[(p,self.folder/(new+p.name[len(name):])) for p in self.beside(name)]
        os.replace(self.path(name),self.path(new))
        for a,b in others:os.replace(a,b)
        if name in self.known:self.known[new]=self.known.pop(name)
    def delete(self,name):
        self.path(name).unlink()
        for p in self.beside(name):p.unlink(missing_ok=True) if p.is_file() else p.rmdir()
        self.known.pop(name,None)

class Bar(tk.Canvas):
    """A rounded button with a name and, below it, a line about it. A name that is
    too long rests, slides to its end, rests, and is back at its beginning."""
    def __init__(self,parent,name,about=None,colour=ROW,over=OVER,act=None,more=None,ink=TEXT):
        big=tkfont.Font(font=('TkDefaultFont',11));small=tkfont.Font(font=('TkDefaultFont',9))
        self.high=big.metrics('linespace')+small.metrics('linespace')+14
        super().__init__(parent,width=WIDTH,height=self.high,bg=BACK,highlightthickness=0,cursor='hand2')
        self.colours=colour,over;self.act=act;self.more=more;r=22;w,h=WIDTH-1,self.high-1
        self.shape=self.create_polygon(r,0,w-r,0,w,0,w,r,w,h-r,w,h,w-r,h,r,h,0,h,0,h-r,0,r,0,0,smooth=True,fill=colour,outline='')
        inner=self.inner=tk.Canvas(self,width=WIDTH-32,height=big.metrics('linespace'),bg=colour,highlightthickness=0,cursor='hand2')
        self.name=inner.create_text(0,0,text=name,anchor='nw',font=big,fill=ink)
        top=6 if about else (self.high-big.metrics('linespace'))//2
        self.create_window(16,top,window=inner,anchor='nw')
        if about:self.create_text(16,top+big.metrics('linespace')+1,text=about,anchor='nw',font=small,fill=QUIET)
        self.beyond=inner.bbox(self.name)[2]-(WIDTH-32)
        for w_ in (self,inner):
            w_.bind('<Enter>',lambda _:self.paint(self.colours[1]));w_.bind('<Leave>',lambda _:self.paint(self.colours[0]))
            w_.bind('<ButtonPress-1>',self.down);w_.bind('<ButtonRelease-1>',self.up);w_.bind('<Button-3>',self.context)
        self.since=time.monotonic();self.timer=self.held=None
        if self.beyond>0:self.slide()
    def paint(self,colour):self.itemconfigure(self.shape,fill=colour);self.inner.configure(bg=colour)
    def slide(self):
        there=self.beyond/45;t=(time.monotonic()-self.since)%(2+there+1.2)
        self.inner.coords(self.name,-round(min(max(t-2,0)/there,1)*self.beyond),0);self.timer=self.after(33,self.slide)
    def down(self,event):
        if self.more:self.held=self.after(600,lambda:self.context(event))
    def up(self,event):
        if self.more:
            if self.held is None:return # it was held
            self.after_cancel(self.held);self.held=None
        if self.act and 0<=event.x<=WIDTH and 0<=event.y<=self.high:self.act()
    def context(self,event):
        if self.held is not None:self.after_cancel(self.held);self.held=None
        if self.more:self.more(event)
    def destroy(self):
        for t in (self.timer,self.held):
            if t is not None:self.after_cancel(t)
        super().destroy()

class GamePanel(tk.Frame):
    """In place of the settings: the games above, which scroll, and what is always there below."""
    def __init__(self,owner):
        super().__init__(owner,bg=BACK,padx=14,pady=12);self.owner=owner
        tk.Label(self,text='Game Mode ON!',bg=BACK,fg=TEXT,font=('TkDefaultFont',17,'bold'),anchor='w').pack(fill='x')
        tk.Label(self,text='a Project ITERUM FastBoot™ module',bg=BACK,fg=AMBER,font=('TkDefaultFont',9),anchor='w').pack(fill='x',pady=(0,10))
        self.low=tk.Frame(self,bg=BACK);self.low.pack(side='bottom',fill='x',pady=(8,0))
        tk.Label(self,textvariable=owner.game_speed,bg=BACK,fg=QUIET,font=('TkDefaultFont',9),anchor='w').pack(side='bottom',fill='x',pady=(8,0));self.low.pack_forget();self.low.pack(side='bottom',fill='x',pady=(8,0))
        self.bottom(False)
        self.view=tk.Canvas(self,bg=BACK,width=WIDTH,height=200,highlightthickness=0);self.view.pack(fill='both',expand=True)
        self.rows=tk.Frame(self.view,bg=BACK);self.view.create_window(0,0,window=self.rows,anchor='nw')
        self.rows.bind('<Configure>',lambda _:self.view.configure(scrollregion=(0,0,WIDTH,self.rows.winfo_height())))
        self.wheel=[self.owner.bind_all(e,self.scroll,add='+') for e in ('<MouseWheel>','<Button-4>','<Button-5>')]
    def bottom(self,playing):
        for w in self.low.winfo_children():w.destroy()
        o=self.owner
        for name,colour,over,act in (('Import MMC',RAISED,OVER,o.game_import),('Turn Game Mode off',RAISED,OVER,o.game_off),('Exit game' if playing else 'Exit',RED,REDDER,o.game_leave if playing else o.close)):
            Bar(self.low,name,None,colour,over,act).pack(pady=(GAP,0))
    def scroll(self,event):
        if not self.winfo_exists() or not self.winfo_ismapped() or self.rows.winfo_height()<=self.view.winfo_height():return
        w=event.widget
        while w is not None and w is not self:w=getattr(w,'master',None)
        if w is self:self.view.yview_scroll(-1 if event.num==4 or event.delta>0 else 1,'units')
    def fill(self,games):
        at=self.view.yview()[0]
        for w in self.rows.winfo_children():w.destroy()
        for i,(name,about) in enumerate(games):Bar(self.rows,name,about,act=lambda n=name:self.owner.game_play(n),more=lambda e,n=name:self.owner.game_options(n,e),ink=AMBER if name==self.owner.playing else TEXT).pack(pady=(GAP if i else 0,0))
        if not games:tk.Label(self.rows,text='No games yet. Import MMC takes a game .zip or a card image.',bg=BACK,fg=QUIET,wraplength=WIDTH-10,justify='left').pack(anchor='w')
        self.view.configure(yscrollincrement=20);self.rows.update_idletasks();self.view.yview_moveto(at)

class GameMode:
    """The part of the launcher that is in charge while Game Mode is on."""
    def game_prepare(self,pref):
        self.game=None;self.game_panel=None;self.playing=self.loading=None;self.game_hold=False
        self.game_var=tk.BooleanVar(value=False) # never on by itself
        self.game_speed=tk.StringVar()
        for v in (self.speed_text,self.fps_text):v.trace_add('write',lambda *_:self.game_speed.set('' if self.speed_text.get()=='-' else self.speed_text.get()+', '+self.fps_text.get()))
        known=pref.get('games');self.library=Library(self.settings.parent/'games',{k:v for k,v in known.items() if isinstance(v,dict)} if isinstance(known,dict) else {})
    def game_toggled(self):
        want=self.game_var.get();self.game_var.set(bool(self.game)) # as it is until it has happened
        if want and not self.game:self.game_on()
        elif not want and self.game:self.game_off()
    def game_ready(self):return bool(self.info and self.info['board']==BOARD and self.info['version'].replace(' ','').startswith(VERSION))
    def game_on(self):
        if self.game or self.card_busy():return
        if self.busy:self.when_idle(self.game_on);return
        if self.manager and self.manager.winfo_exists():messagebox.showinfo('Game Mode','Close Browse first.',parent=self);return
        if not self.game_ready():messagebox.showinfo('Game Mode','Game Mode is for the N-Gage QD (RH-29) with firmware 4.10. Select that firmware first.',parent=self);return
        if self.session:
            if not messagebox.askyesno('Game Mode','The phone will be restarted for Game Mode. Unsaved game progress is lost.\n\nTurn Game Mode on now?',parent=self):return
            self.release_keys();self.state.set('Stopping phone...');self.submit(self.session.close,lambda _:(self.stopped(),self.closing or self.game_enter()));return
        self.game_enter()
    def game_settings(self):
        env=self.options();env.pop('ITERUM_FRESH',None)
        env.update(ITERUM_BATTERY='charge 100 load auto charger off',ITERUM_CARD_RECOVERY='0');return env
    def game_enter(self):
        mcu,ppm=self.mcu.get(),self.ppm.get() or None;profile=self.profile.get()
        def start(settings):self.debug_describe({'board':BOARD,'version':'Game Mode'},settings);return CoreSession(BOARD,mcu,ppm,profile=profile,sync=True,options=settings)
        self.game=GamePhone(start,self.settings.parent/'frozen'/f'{BOARD}-{profile}.phone',self.game_settings())
        self.game_var.set(True);self.config.pack_forget();self.game_panel=GamePanel(self);self.game_panel.pack(side='left',fill='y',before=self.phone_area)
        for k in ('menu',):self.buttons[k].state(['disabled'])
        self.show(None);self.game_list();self.state.set('Getting the phone ready... The first time this takes a while. You can choose a game already.')
        self.game_task(self.game.up,lambda _:self.game_idle(),self.game_failed)
    def game_task(self,fn,done=None,fail=None):
        self.game.settings=self.game_settings() # read here, on the window's thread
        def after(r):
            self.session=self.game.session if self.game else None
            if done:done(r)
        def failed(e):
            self.session=self.game.session if self.game else None
            (fail or self.game_failed)(e)
        self.task(fn,after,failed)
    def game_idle(self):
        if self.loading or self.playing or self.closing:return
        self.lock(True);self.state.set('Choose a game.' if self.library.names() else 'Import a game to begin.')
    def game_list(self):
        if self.game_panel:self.game_panel.fill([(n,self.library.about(n)) for n in self.library.names()]);self.save_settings()
    def game_failed(self,e):
        """The phone itself stopped: its frozen self takes over."""
        self.game_stop_playing();text=str(e)
        if self.closing or not self.game:return
        if self.unlock(e):self.state.set('Getting the phone ready...');self.game_task(self.game.back,lambda _:self.game_idle());return
        messagebox.showerror('Game Mode',text,parent=self)
        def hopeless(e):
            self.game.session=None;messagebox.showerror('Game Mode','The phone could not be started again.\n\n'+str(e),parent=self);self.game_leave_mode()
        self.game_task(self.game.back,lambda _:self.game_idle(),hopeless)
    def game_stop_playing(self):
        self.playing=self.loading=None;self.release_keys();self.keys_in.reset();self.stop_sound();self.paused.set(False);self.no_reading();self.show(None)
        if self.game_panel:self.game_panel.bottom(False);self.game_list()
    # Games
    def game_import(self,path=None):
        if not self.game or self.loading or self.job:return
        if path is None:path=self.browse_card_file()
        if not path:return
        path=self.assets.absolute(path)
        if self.playing and not self.game_ask_exit():return
        self.game.hurry.set();self.loading='import';self.state.set('Preparing the card...')
        def added(name):self.loading=None;self.game_list();self.game_play(name,True)
        def failed(e):self.loading=None;self.state.set('No card created.');messagebox.showerror('Import MMC',str(e),parent=self);self.game_idle()
        def add():self.task(lambda:self.library.add(path),added,failed)
        self.game_finish(add) if self.playing else add()
    def game_play(self,name,sure=False):
        if not self.game or self.loading or self.closing:return
        if self.playing==name:self.focus_set();return
        if self.playing:
            if sure or self.game_ask_exit():self.game_finish(lambda:self.game_play(name))
            return
        self.loading=name;self.game.stop.clear();self.game.hurry.set();self.focus_set();self.show(None);self.state.set(f'Starting {name}...')
        card=self.library.path(name);rw=self.library.writable(name)
        def begin():return self.game.begin(card,rw,card_ready.needed(card,self.library.facts(name)))
        def begun(problem):
            self.loading=None
            if problem is None:
                self.playing=name;self.keys_in.reset();self.due=time.monotonic();self.lock(True);self.game_panel.bottom(True);self.game_list();self.state.set(name);self.start_sound();return
            self.state.set('Closing the game...')
            def returned(_):
                self.game_idle()
                if not problem or self.closing:return
                if self.unlock(problem):self.game_play(name)
                else:messagebox.showerror('Game Mode',problem,parent=self)
            self.game_task(self.game.back,returned)
        self.game_task(begin,begun,self.game_failed)
    def game_ask_exit(self):
        self.release_keys();self.game_hold=True
        try:return messagebox.askokcancel(f'Exit {self.playing}?','Its progress since the last save is lost.',parent=self)
        finally:self.game_hold=False
    def game_leave(self):
        """End, or the red button."""
        if self.loading and self.loading!='import':
            if not self.game.stop.is_set():self.game.stop.set();self.state.set('Closing the game...')
        elif self.playing and self.game_ask_exit() and self.playing:self.game_finish()
    def game_finish(self,then=None):
        self.game_stop_playing();self.state.set('Closing the game...')
        def closed(_):
            if then:then();return
            self.game_list();self.game_idle()
            # The phone is switched off and on behind the list, for the next game.
            if self.game and not self.closing:self.game.hurry.clear();self.game_task(self.game.renew,lambda _:self.game_idle())
        self.game_task(self.game.finish,closed)
    def game_changed(self):
        """A setting that only a phone that starts takes over."""
        self.game.stale=True
        if self.playing or self.loading:self.state.set('Saved. Applies after this game.')
        else:self.state.set('Restarting the phone...');self.game.hurry.set();self.game_task(self.game.renew,lambda _:self.game_idle())
    def game_options(self,name,event):
        if self.loading:return
        m=tk.Menu(self,tearoff=False);busy='disabled' if self.playing==name else 'normal';rw=self.library.writable(name)
        m.add_command(label='Play',command=lambda:self.game_play(name));m.add_separator()
        m.add_command(label='Rename...',state=busy,command=lambda:self.game_rename(name))
        m.add_command(label='Make read-only' if rw else 'Make writable',state=busy,command=lambda:self.game_write(name,not rw))
        m.add_command(label='Delete...',state=busy,command=lambda:self.game_delete(name))
        try:m.tk_popup(event.x_root,event.y_root)
        finally:m.grab_release()
    def game_rename(self,name):
        new=name
        while True:
            new=simpledialog.askstring('Rename','Name of the game:',initialvalue=new,parent=self)
            if new is None:return
            new=re.sub(r'\s+',' ',new).strip()
            if new==name:return
            problem=bad_name(new) or (new.casefold()!=name.casefold() and new.casefold() in {n.casefold() for n in self.library.names()} and 'Another game has this name.')
            if not problem:
                try:self.library.rename(name,new);self.game_list();return
                except OSError as e:problem=str(e)
            messagebox.showerror('Rename',problem,parent=self)
    def game_write(self,name,on):
        try:ecp=on and self.library.facts(name)['ecp']
        except (OSError,StorageError,ValueError):ecp=False
        if ecp and messagebox.askyesno('Copy-protected game','This game expects a read-only card. With a writable one it can damage its own files.\n\nKeeping the card read-only is recommended. Your progress is saved on the phone, not on the card.\n\nKeep it read-only?',icon='warning',default='yes',parent=self):return
        self.library.set_writable(name,on);self.game_list()
    def game_delete(self,name):
        if not messagebox.askokcancel(f'Delete {name}?','The card and everything the phone wrote to it will be removed from ITERUM. The file you imported stays, and so do games saved on the phone.',icon='warning',default='cancel',parent=self):return
        try:self.library.delete(name)
        except OSError as e:messagebox.showerror('Delete',str(e),parent=self)
        self.game_list();self.game_idle()
    # Out of it
    def game_off(self):
        if not self.game:return
        if self.loading:self.state.set('A game is loading. Press End to give it up first.');return
        if self.playing and not self.game_ask_exit():return
        self.game_end(self.game_leave_mode)
    def game_end(self,then):
        playing=bool(self.playing);self.game_stop_playing();self.game.stop.set();self.game.hurry.set();self.state.set('Saving...')
        def failed(e):
            if self.game and self.game.session:self.game.session.drop();self.game.session=None
            self.session=None;messagebox.showerror('Game Mode',str(e),parent=self);then()
        self.game_task(lambda:self.game.end(playing),lambda _:then(),failed)
    def game_leave_mode(self):
        self.game=None;self.session=None;self.game_var.set(False)
        if self.game_panel:self.game_panel.destroy();self.game_panel=None
        self.buttons['menu'].state(['!disabled']);self.config.pack(side='left',fill='y',before=self.phone_area);self.stopped();self.save_settings()
