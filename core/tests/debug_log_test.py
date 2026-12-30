import sys,tempfile,time,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'tools'))
import debug_log
from debug_log import LOG,Follower,Performance,between

class DebugLogTest(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.dir=Path(self.tmp.name);LOG.place(self.dir/'new');LOG.set(False);self.limit=debug_log.LIMIT
    def tearDown(self):LOG.set(False);debug_log.LIMIT=self.limit;self.tmp.cleanup()
    def test_off_by_default(self):
        LOG.note('nothing');self.assertFalse(LOG.path.exists());self.assertEqual(LOG.size(),0)
    def test_lines_have_the_time(self):
        LOG.set(True);LOG.note('one\n\ntwo');self.assertRegex(LOG.path.read_text(),r'^\d{4}-\d\d-\d\d \d\d:\d\d:\d\d \[CORE\] one\n\S+ \S+ \[CORE\] two\n$')
    def test_oldest_lines_go(self):
        debug_log.LIMIT=2000;LOG.set(True)
        for i in range(500):LOG.note(f'line {i}')
        self.assertLess(LOG.size(),4200);LOG.save(self.dir/'out');text=(self.dir/'out').read_text().splitlines()
        self.assertTrue(text[-1].endswith('line 499'));n=[int(l.split()[-1]) for l in text];self.assertEqual(n,list(range(n[0],500)))
        LOG.clear();self.assertEqual(LOG.size(),0)
    def test_follows_a_core(self):
        LOG.set(True);p=self.dir/'core'
        with p.open('w') as f:
            f.write('before\n');f.flush();w=Follower(p);f.write('MMC CMD17\nDEVICE: IMEI 350000000000006 (set)\nhalf');f.flush();time.sleep(.3);f.write(' a line\n');f.flush();w.end()
        self.assertEqual([l[20:] for l in LOG.path.read_text().splitlines()],['[MMC] CMD17','[DEVICE] IMEI (left out) (set)','[CORE] half a line'])
    def test_performance(self):
        a=(0,0,0,0,0,0);self.assertEqual(between(a,(208000000,30,9,20,4,52000000),2),'2.0 s of phone time in 2.0 s, speed 100%, 15.0 FPS, phone CPU 75% busy, card read 10 KB, written 2 KB')
        LOG.set(True);p=Performance();p.reading(a);p.slice(.01);p.reading(a);self.assertFalse(LOG.path.exists());p.mark=(p.mark[0]-6,a);p.reading(a);self.assertIn('[PERF] ',LOG.path.read_text())

if __name__=='__main__':unittest.main()
