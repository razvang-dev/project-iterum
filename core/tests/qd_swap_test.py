import unittest,sys,hashlib
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from qd_swap import matches,status,reinsert,safe_eject
from storage_client import StorageError
class Fake:
 def __init__(self,board='rh29',state='1 1 1 0 0'):
  self.board=board;self.card=Path('card.img');self.state=state;self.calls=[]
 def command(self,cmd):
  self.calls.append(cmd)
  if cmd=='card status':return ['CARDSTATUS '+self.state]
  if cmd=='card browse-insert':self.state='1 1 1 0 0'
  return []
 def shot(self):return b'P6\n176 208\n255\n'+bytes(176*208*3)
 def key(self,k):self.calls.append('key '+k)
 def run(self,t):self.calls.append('run')
class Test(unittest.TestCase):
 def test_signature(self):
  f=Fake();t=(0,0,5,2,hashlib.sha256(bytes(30)).hexdigest())
  self.assertTrue(matches(f.shot(),t))
  self.assertFalse(matches(f.shot()[:-1],t))
  self.assertFalse(matches(b'wrong',t))
 def test_refuses_unrecognized_menu(self):
  f=Fake()
  with self.assertRaises(StorageError):safe_eject(f)
  self.assertNotIn('card browse-eject',f.calls)
 def test_readonly_card_needs_no_menu(self):
  f=Fake(state='1 1 1 0 1')
  def command(cmd,old=f.command):
   r=old(cmd)
   if cmd=='card browse-eject':f.state='1 0 1 1 1'
   return r
  f.command=command;safe_eject(f)
  self.assertIn('card browse-eject',f.calls);self.assertFalse([c for c in f.calls if c.startswith('key')])
 def test_unrecognized_menu_never_selected(self):
  f=Fake()
  with self.assertRaises(StorageError):safe_eject(f)
  self.assertEqual({c for c in f.calls if c.startswith('key')},{'key power','key up'})
 def test_nem4_refused(self):
  f=Fake('nem4')
  with self.assertRaises(StorageError):safe_eject(f)
  self.assertEqual(f.calls,[])
 def test_detached_reinsert(self):
  f=Fake(state='1 0 1 1 0')
  reinsert(f)
  self.assertIn('card browse-insert',f.calls)
  self.assertTrue(status(f)[1])
 def test_bad_status(self):
  with self.assertRaises(StorageError):status(Fake(state='1 0 1 1 invalid'))
if __name__=='__main__':unittest.main()
