#!/usr/bin/env python3
"""Game Mode without a window: game_mode_smoke.py MCU PPM CARD.img [rw] ... Every
card is copied, started, left while it loads, started again and closed."""
from pathlib import Path
import shutil,sys,tempfile,threading,time
from storage_client import CoreSession
from game_phone import GamePhone
import card_ready
from game_card import card_facts
def main(mcu,ppm,*cards):
    work=Path(tempfile.mkdtemp(prefix='iterum-games-'));log=lambda *a:print(f'{time.time()-t0:7.1f}s',*a,flush=True);t0=time.time()
    def start(settings):return CoreSession('rh29',mcu,ppm,sync=True,state_dir=work/'devices',options=settings)
    p=GamePhone(start,work/'frozen'/'phone',{'ITERUM_BATTERY':'charge 100 load auto charger off','ITERUM_CARD_RECOVERY':'0'})
    def picture(n):(work/(n+'.ppm')).write_bytes(p.session.shot())
    try:
        p.up();log('ready, frozen before:',p.session.thawed,'phone time',p.session.ticks//104000000);picture('home')
        cards=list(cards)
        while cards:
            source=Path(cards.pop(0));rw=bool(cards and cards[0]=='rw' and cards.pop(0));card=work/source.name;shutil.copyfile(source,card);facts=card_facts(card)
            timer=threading.Timer(3,p.stop.set);timer.start();r=p.begin(card,rw,card_ready.needed(card,facts));timer.cancel();log(card.name,'cut short:',repr(r))
            assert r in ('',None)
            if r=='':p.back();log('  back, thawed:',p.session.thawed);assert p.session.thawed
            else:p.finish()
            p.stop.clear();since=p.session.ticks;r=p.begin(card,rw,card_ready.needed(card,facts));log('  started' if r is None else r,f'in {(p.session.ticks-since)/104e6:.1f} s of phone time');assert r is None,r
            picture(card.stem+'-first');states=set()
            for _ in range(300):p.run(1/30,False);states.add(p.step(p.session.shot(),1/30))
            picture(card.stem+'-10s');log('  while it runs:',states);assert 'over' not in states
            p.finish();log('  closed');p.renew();log('  renewed');picture(card.stem+'-after')
        p.end(False);p.up();log('next time, frozen before:',p.session.thawed);assert p.session.thawed;p.end(False)
    finally:
        if p.session:p.session.drop()
    print('PASS',work)
if __name__=='__main__':
    if len(sys.argv)<4:raise SystemExit(__doc__)
    main(*sys.argv[1:])
