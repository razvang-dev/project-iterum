#!/usr/bin/env python3
"""Qualified stock English RH-29 4.10 native Browse test on a cloned profile.

Provide a previously initialized, normal-shutdown device profile root.
Never run against a user's live profile directory. Output must not exist.
"""
import argparse,pathlib,shutil
from storage_client import CoreSession,StorageClient,BASE
from native_presets import clone
from mmc_browse import MMCClient
from qd_swap import safe_eject,reinsert,status
from maintenance import locate_grid
def main():
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('--mcu',type=pathlib.Path,required=True)
 p.add_argument('--ppm',type=pathlib.Path,required=True)
 p.add_argument('--profiles',type=pathlib.Path,required=True)
 p.add_argument('--profile',default='default')
 p.add_argument('--out',type=pathlib.Path,required=True)
 a=p.parse_args()
 d=a.out.resolve()
 d.mkdir(parents=True,exist_ok=False)
 shutil.copytree(a.profiles.resolve(),d/'profiles',ignore=shutil.ignore_patterns('*.lock'))
 card=d/'edited.img';clone(8,card,'rh29')
 s=CoreSession('rh29',a.mcu,a.ppm,card,a.profile,False,True,state_dir=d/'profiles')
 try:
  s.run(6900000000)
  print('started stock QD',status(s),flush=True)
  safe_eject(s);print('safe removal',status(s),flush=True)
  (d/'safe.ppm').write_bytes(s.shot())
  assert not pathlib.Path(str(card)+'.iterum-card.lock').exists()
  m=MMCClient(card);data=b'ITERUM live edit, native RFs proof\x00'*160
  src=d/'payload.bin';src.write_bytes(data);m.upload(src,'E:\\NewFile.bin')
  # The test-only reader is added to this disposable MMC, not C:.
  # Ordinary Browse requires no guest app.
  m.upload(BASE/'guest/package/System/Apps/IterumStorage','E:\\System\\Apps\\IterumStorage')
  side=pathlib.Path(str(card)+'.iterum-cid');identity=side.read_bytes()
  reinsert(s);assert side.read_bytes()==identity
  (d/'inserted.ppm').write_bytes(s.shot())
  s.run(520000000);s.key('menu');s.run(400000000)
  for _ in range(8):
   frame=s.shot();(d/'menu.ppm').write_bytes(frame);sel,goal=locate_grid(frame)
   if sel==goal:s.key('select');s.run(450000000);break
   dy=goal[0]-sel[0];dx=goal[1]-sel[1]
   s.key('down' if dy>0 else 'up' if dy<0 else 'right' if dx>0 else 'left');s.run(30000000)
  if not s.status():raise RuntimeError('Native reader not available')
  c=StorageClient(s);items=c.list('E:\\')
  assert any(e.name.lower()=='newfile.bin' and e.size==len(data) for e in items)
  assert b''.join(c.read('E:\\NewFile.bin'))==data
  print('PASS: native RFs reads newly pasted bytes without restart')
  print('C apps',c.list('C:\\System\\Apps'))
 finally:s.close()
if __name__=='__main__':main()
