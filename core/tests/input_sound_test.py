#!/usr/bin/env python3
import array,sys,time,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from keyboard import *
from sound_out import Player,BLOCK
class Keys(unittest.TestCase):
 def test_defaults_are_unique_and_known(self):
  keys=[k for v in DEFAULTS.values() for k in v];self.assertEqual(len(keys),len(set(keys)))
  self.assertEqual(set(DEFAULTS),{n for n,_ in PHONE_KEYS});self.assertFalse(set(keys)&RESERVED);self.assertEqual(clean_mapping(None),DEFAULTS)
 def test_lookup(self):
  m=clean_mapping(None)
  for sym,name in (('Up','up'),('KP_Up','up'),('KP_5','5'),('5','5'),('X','5'),('KP_Enter','select'),('KP_Multiply','star'),('F9',None)):self.assertEqual(lookup(m,sym),name,sym)
  m['menu']=['KP_5'];self.assertEqual(lookup(m,'KP_5'),'menu');self.assertEqual(lookup(m,'5'),'5')
 def test_bad_settings(self):
  m=clean_mapping({'up':['a','a','F5',3],'down':['a','s'],'left':'x','junk':['b']})
  self.assertEqual((m['up'],m['down'],m['left']),(['a'],['s'],[]));self.assertNotIn('junk',m);self.assertEqual(m['right'],['Right'])
 def run_feed(self,f,until,step=3466666):
  sent=[]
  for t in range(0,until,step):f.feed(lambda c,t=t:sent.append((t,c)),t)
  return sent
 def test_short_tap_is_stretched(self):
  f=KeyFeed();f.press('5','pc');f.release('5','pc');(a,x),(b,y)=self.run_feed(f,40000000)
  self.assertEqual((x,y),('hold 5','release 5'));self.assertGreaterEqual(b-a,KeyFeed.HOLD)
 def test_double_tap_stays_double(self):
  f=KeyFeed()
  for _ in range(2):f.press('5','pc');f.release('5','pc')
  self.assertEqual([c for _,c in self.run_feed(f,80000000)],['hold 5','release 5']*2)
 def test_keys_together_and_two_sources(self):
  f=KeyFeed();f.press('up','pc');f.press('5','pc');self.assertEqual(self.run_feed(f,1),[(0,'hold up'),(0,'hold 5')])
  f.press('5','mouse');f.release('5','pc');self.assertEqual(f.held(),{'up','5'})
  f.release_all();sent=[];f.feed(sent.append,10**9);self.assertEqual(sorted(sent),['release 5','release up'])
class Device:
 def __init__(self):self.out=array.array('h')
 def write(self,b):self.out.frombytes(b);time.sleep(.0005)
 def close(self):self.closed=True
class Sound(unittest.TestCase):
 def play(self,data,volume=100,wait=.15):
  d=Device();p=Player(d,authentic=False);p.volume=volume;p.add(data);time.sleep(wait);p.close();self.assertTrue(d.closed);return p,d.out
 def test_every_sample_in_order_then_silence(self):
  want=array.array('h',(i%2000+1 for i in range(BLOCK*20)));p,out=self.play(want.tobytes())
  start=out.index(1);self.assertEqual(out[start:start+len(want)],want);self.assertFalse(any(out[-BLOCK:]));self.assertEqual(p.pauses,1)
 def test_waits_for_a_little_first(self):
  _,out=self.play(array.array('h',[5]*BLOCK).tobytes());self.assertFalse(any(out))
 def test_volume_and_overrun(self):
  p,out=self.play(array.array('h',[1000]*(BLOCK*100)).tobytes(),50);self.assertEqual(max(out),500);self.assertEqual(out.count(500)//BLOCK,Player.START//BLOCK)
class Speaker(unittest.TestCase):
 def test_impulse_and_contiguous_blocks(self):
  from speaker_filter import SpeakerFilter,H
  import math,random
  x=array.array('h',[16000]+[0]*1023);f=SpeakerFilter()
  y=f.apply(x,True)
  self.assertEqual(list(y),[math.floor(16000*h+.5) for h in H]+[0]*512)
  r=random.Random(626);x=array.array('h',(r.randrange(-32768,32768) for _ in range(2017)))
  f.reset();all_at=f.apply(x,True);f.reset();out=array.array('h')
  pos=0
  for n in [1,127,480,3,256,512,39,599]:out.extend(f.apply(x[pos:pos+n],True));pos+=n
  out.extend(f.apply(x[pos:],True))
  self.assertEqual(all_at,out)
  expected=[]
  for i in range(len(x)):
   y=math.fsum(H[k]*x[i-k] for k in range(min(len(H),i+1)))
   expected.append(max(-32768,min(32767,math.floor(y+.5))))
  self.assertEqual(list(all_at),expected)
 def test_clean_switches_history_and_reset(self):
  from speaker_filter import SpeakerFilter,H
  import random
  r=random.Random(21);x=array.array('h',(r.randrange(-32768,32768) for _ in range(1500)))
  f=SpeakerFilter();reference=f.apply(x,True);f.reset()
  self.assertEqual(f.apply(x[:500],False),x[:500])
  self.assertEqual(f.apply(x[500:1000],True)[241:],reference[741:1000])
  self.assertEqual(f.apply(x[1000:],False)[241:],x[1241:])
  f.reset();self.assertFalse(any(f.apply(array.array('h',[0]*600),True)))
 def test_default_player_profile(self):
  d=Device();p=Player(d)
  try:self.assertTrue(p.authentic)
  finally:p.close()
if __name__=='__main__':unittest.main()
