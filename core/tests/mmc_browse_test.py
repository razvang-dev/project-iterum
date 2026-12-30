import pathlib,tempfile,sys,hashlib
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from native_presets import clone
from mmc_browse import MMCClient
from inspect_card import inspect
from storage_client import StorageError
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d);game=p/'Example game';game.mkdir();(game/'System').mkdir();(game/'System'/'Long filename.dat').write_bytes(bytes(range(256))*33);(game/'blank.dat').write_bytes(b'')
 for board in ('nem4','rh29'):
  for size in (8,16,32,64,128):
   image=p/f'{board}-{size}.img';clone(size,image,board)
   orig=inspect(image);side=pathlib.Path(str(image)+'.iterum-cid');side.write_bytes(b'preserve identity')
   m=MMCClient(image);m.upload(game,'E:\\Example game')
   m.mkdir('E:\\Other folder')
   m.rename('E:\\Example game\\System\\Long filename.dat','E:\\Other folder\\Renamed.bin')
   target=p/f'{board}-{size}.bin';m.download('E:\\Other folder\\Renamed.bin',target)
   assert target.read_bytes()==(game/'System'/'Long filename.dat').read_bytes()
   before=image.read_bytes()
   try:m.upload(game,'E:\\Example game');raise AssertionError('overwrote existing folder')
   except StorageError:pass
   assert image.read_bytes()==before
   m.delete('E:\\Example game');m.delete('E:\\Other folder')
   final=inspect(image)
   assert orig['geometry']==final['geometry'] and orig['entries']==final['entries']
   assert final['fat_copies_identical'] and side.read_bytes()==b'preserve identity'
   print(board,size,'MiB: import, rename, export, duplicate rollback, delete, native metadata and CID retained')
