import hashlib,sys,tempfile,threading,types,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import game_phone
from game_phone import GamePhone,Look
from storage_client import StorageError
def ppm(fill=b'\0\0\0',parts=()):
    raw=bytearray(fill*(176*208))
    for x,y,w,h,colour in parts:
        for r in range(y,y+h):raw[(r*176+x)*3:(r*176+x+w)*3]=colour*w
    return b'P6\n176 208\n255\n'+bytes(raw)
RED=b'\xff\0\0';BLUE=b'\0\0\xff';WHITE=b'\xff'*3
def print_(w,h,colour):return hashlib.sha256(colour*(w*h)).hexdigest()
class Marks(unittest.TestCase):
    """The rules, with flat colours for Nokia's fingerprints."""
    def setUp(self):
        self.old={k:getattr(game_phone,k) for k in ('PLAIN','BAR')}
        game_phone.PLAIN=print_(11,14,RED);game_phone.BAR=print_(90,8,RED)
    def tearDown(self):
        for k,v in self.old.items():setattr(game_phone,k,v)
    antenna=(0,29,11,14,RED);bar=(70,30,90,8,RED);body=(20,100,40,40,RED)
    def phone(self):return GamePhone(None,'x',{})
    def test_home_ends_a_game(self):
        p=self.phone();home=ppm(WHITE,[self.antenna]);self.assertTrue(Look(home).outside)
        self.assertEqual([p.step(home,.2) for _ in range(3)],['hide','hide','over'])
    def test_a_moment_of_home_does_not(self):
        p=self.phone();home=ppm(WHITE,[self.antenna]);p.step(home,.4);self.assertEqual(p.step(ppm(BLUE),.1),'show');self.assertEqual(p.step(home,.4),'hide')
    def test_application_with_title_bar_is_a_game(self):
        p=self.phone();app=ppm(WHITE,[self.antenna,self.bar,self.body]);self.assertFalse(Look(app).outside)
        self.assertEqual([p.step(app,.3) for _ in range(4)],['keep','keep','show','show'])
    def test_empty_title_bar_is_not_shown(self):
        p=self.phone();bare=ppm(WHITE,[self.antenna,self.bar]);self.assertEqual({p.step(bare,.3) for _ in range(9)},{'keep'})
        self.assertEqual(p.step(ppm(BLUE,[self.body]),.3),'show')
    def test_size(self):
        with self.assertRaises(StorageError):Look(b'P6\n176 208\n255\n'+bytes(5))
class Session:
    """A phone that never shows a game."""
    def __init__(self,thawed=True,fail=None):self.thawed=thawed;self.ticks=self.booted=0;self.calls=[];self.fail=fail;self.proc=types.SimpleNamespace(poll=lambda:None);self.dropped=self.closed=False
    def command(self,c):
        self.calls.append(c)
        if self.fail and c.startswith(self.fail):raise StorageError('ERROR no such card')
        return ['PREPARED done 100'] if c=='card prepared' else []
    def run(self,t):pass
    def shot(self):return ppm()
    def sound(self):return b''
    def drop(self):self.dropped=True
    def close(self):self.closed=True
class Phone(unittest.TestCase):
    def make(self,**kw):
        made=[]
        def start(settings):s=Session(**kw);s.settings=settings;made.append(s);return s
        d=tempfile.TemporaryDirectory();self.addCleanup(d.cleanup);f=Path(d.name)/'a.phone';f.write_bytes(b'x');p=GamePhone(start,f,{'A':'1'});p.up();return p,made
    def test_thaws_what_is_there(self):
        p,made=self.make();self.assertEqual(made[0].settings,{'A':'1','ITERUM_THAW':str(p.frozen)});self.assertEqual(p.settings,{'A':'1'})
    def test_a_game_given_up_leaves_nothing(self):
        p,made=self.make();p.stop.set();self.assertEqual(p.begin('c.img',False,False),'');p.back();self.assertTrue(made[0].dropped);self.assertFalse(made[0].closed);self.assertEqual(len(made),2)
    def test_mode_and_refusal(self):
        p,made=self.make(fail='card open');self.assertEqual(p.begin('c.img',True,False),'no such card')
        self.assertIn('card set ITERUM_CARD_MODE rw',made[0].calls);self.assertIn('card set ITERUM_CARD_RECOVERY 0',made[0].calls)
    def test_new_settings_need_a_new_core(self):
        p,made=self.make();p.stale=True;p.hurry.set();p.renew();self.assertTrue(made[0].closed);self.assertEqual(len(made),2);self.assertFalse(p.stale)
    def test_no_time_to_renew(self):
        p,made=self.make();p.hurry.set();p.renew();self.assertEqual(len(made),1);self.assertNotIn('restart sync',made[0].calls)
class Games(unittest.TestCase):
    def setUp(self):
        try:import tkinter
        except ImportError:self.skipTest('no tkinter')
        from game_mode import Library
        d=tempfile.TemporaryDirectory();self.addCleanup(d.cleanup);self.dir=Path(d.name);self.known={};self.lib=Library(self.dir/'games',self.known)
        game=self.dir/'Some Game';(game/'system/apps/x').mkdir(parents=True);(game/'system/apps/x/x.app').write_bytes(b'app');(game/'nokia.dat').write_bytes(bytes(20));self.game=game
        plain=self.dir/'Files';plain.mkdir();(plain/'a.txt').write_text('a');self.plain=plain
    def test_games_are_read_only(self):
        n=self.lib.add(self.game);self.assertEqual(n,'Some Game');self.assertFalse(self.lib.writable(n));self.assertEqual(self.lib.about(n),'8 MB, non-ECP game, R/O')
        self.lib.set_writable(n,True);self.assertTrue(self.lib.about(n).endswith('R/W'));self.assertEqual(self.lib.add(self.game),'Some Game 2')
    def test_other_cards_are_writable(self):self.assertEqual(self.lib.about(self.lib.add(self.plain)),'8 MB, ordinary card, R/W')
    def test_rename_takes_all_along(self):
        n=self.lib.add(self.game);side=Path(str(self.lib.path(n))+'.iterum-recovered-cid');side.write_text('id');self.lib.set_writable(n,True)
        self.lib.rename(n,'Other');self.assertEqual(self.lib.names(),['Other']);self.assertTrue(self.lib.writable('Other'));self.assertFalse(side.exists());self.assertTrue(Path(str(self.lib.path('Other'))+'.iterum-recovered-cid').is_file())
    def test_delete_leaves_the_source(self):
        n=self.lib.add(self.game);Path(str(self.lib.path(n))+'.iterum-recovered-cid').write_text('id');self.lib.delete(n);self.assertEqual(list(self.lib.folder.iterdir()),[]);self.assertEqual(self.known,{});self.assertTrue(self.game.is_dir())
    def test_a_bad_file_leaves_nothing(self):
        bad=self.dir/'bad.zip';bad.write_bytes(b'not a zip')
        with self.assertRaises(Exception):self.lib.add(bad)
        self.assertEqual(list(self.lib.folder.iterdir()),[]);self.assertEqual(self.known,{})
    def test_names(self):
        from game_mode import bad_name
        for n in ('','a/b','a:b','CON','con.x','.x','x.','x'*200):self.assertTrue(bad_name(n),n)
        for n in ('Tomb Raider','X (v1.0) - 2',"Clancy's",'Răzvan'):self.assertIsNone(bad_name(n))
if __name__=='__main__':unittest.main()
