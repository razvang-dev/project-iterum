import sys, tempfile, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from storage_client import StorageClient, StorageError, normalize, join, parent, CHUNK
class Fake:
 def __init__(self,reply):self.reply=reply;self.commands=[]
 def command(self,s):self.commands.append(s);return self.reply
class ClientTests(unittest.TestCase):
 def test_paths(self):
  self.assertEqual(normalize('c:/Nokia/Others/'),'C:\\Nokia\\Others')
  self.assertEqual(parent('C:\\Nokia'),'C:\\')
  self.assertEqual(parent('E:\\a\\b'),'E:\\a')
  for p in ('Z:\\','C:\\..\\x','C:\\a\\.','C:\\a*','C:\\a\\\\b','C:a'):
   with self.assertRaises(StorageError):normalize(p)
 def test_no_data_reply(self):
  f=Fake(['STORAGE 0 0']);StorageClient(f).mkdir('C:\\New')
  self.assertTrue(f.commands[0].startswith('storage '))
 def test_error(self):
  with self.assertRaises(StorageError):StorageClient(Fake(['STORAGE -11 0 '])).mkdir('E:\\Existing')
 def test_download_preservation(self):
  with tempfile.TemporaryDirectory() as d:
   path=Path(d)/'a';path.write_bytes(b'unchanged')
   with self.assertRaises(StorageError):StorageClient(Fake([])).download('C:\\a',path)
   self.assertEqual(path.read_bytes(),b'unchanged')
 def test_read(self):
  self.assertEqual(b''.join(StorageClient(Fake(['STORAGE 0 0 4869'])).read('C:\\a')),b'Hi')
if __name__=='__main__':unittest.main()
