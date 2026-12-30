"""Cards in and out of a running QD. A writable card and live Browse use the stock English safe removal UI when recognized."""
import hashlib
import re
from storage_client import StorageError

# Signatures of the relevant stable text portions on genuine RH-29 4.10
# firmware, not simulated screens. No wallpaper, clock or signal fields.
MENU=(6,61,153,17,'d222065d8e708ead17a8ba0080758534657cfca0fc1b7adde161dfdaffc18ea4')
SAFE=(7,120,125,52,'30dcba2ae0bb0bacab318e59bc1a47f78acac5279033574703b6b1ab5b872a1b')

CANCEL=(116,190,60,18,'3ca134c458abac82466fe95bf5974a2127b883b665342cf88cbd4425effd8aa2')
SECOND=104000000
EARLY=10*SECOND # from when on a phone that has started takes a card
HOME=30*SECOND # and from when on it opens the menu a writable card is removed with

def matches(ppm,template):
    parts=ppm.split(b'\n',3)
    if len(parts)!=4 or parts[:3]!=[b'P6',b'176 208',b'255'] or len(parts[3])!=176*208*3:return False
    x,y,w,h,expected=template;raw=parts[3]
    data=b''.join(raw[(r*176+x)*3:(r*176+x+w)*3] for r in range(y,y+h))
    return hashlib.sha256(data).hexdigest()==expected

def status(session):
    lines=session.command('card status')
    if len(lines)!=1 or not lines[0].startswith('CARDSTATUS '):raise StorageError('Card status unavailable')
    fields=lines[0].split()[1:]
    if len(fields)!=5 or any(n not in ('0','1') for n in fields):raise StorageError('Invalid card status')
    return tuple(n=='1' for n in fields) # fitted, inserted, powered, detached, writeProtected

def safe_eject(session):
    if session.board not in ('rh29','rh47') or not session.card:raise StorageError('Live E: Browse requires QD with a mounted MMC')
    fitted,inserted,powered,detached,writeprotected=status(session)
    if detached:return
    if not fitted or not inserted:raise StorageError('MMC is not mounted')
    release(session,writeprotected)
    # Confirmed by genuine guest screen; save and unlock before host editing.
    session.command('card browse-eject')
    if status(session)[3] is not True:raise StorageError('Card was not released for Browse')
    session.run(150000000)

def release(session,writeprotected):
    """Gets the phone to let go of its card."""
    # The firmware lists Remove mem. card for a writable card only. One it can
    # only read holds nothing unsaved and is simply pulled out, as on the phone.
    frame=None if writeprotected else session.shot()
    if frame and not matches(frame,SAFE):
        if not matches(frame,MENU):
            session.key('power')
            for _ in range(40): # it can take a while when a game is loading
                session.run(50000000);frame=session.shot()
                if matches(frame,MENU):break
        # It may open on the current profile. Moving the bar selects nothing.
        for _ in range(10):
            if matches(frame,MENU):break
            session.key('up');session.run(30000000);frame=session.shot()
        if not matches(frame,MENU):
            if matches(frame,CANCEL):session.key('rsk')
            raise StorageError('Safe removal menu not recognized. Use the QD power menu to select Remove mem. card and retry when the firmware displays its safe removal notice. For unsupported menu layouts, power off and use Browse.')
        session.key('lsk')
        # Allow the native filesystem to close files/flush before seeing its
        # own completion notice. Never substitute an artificial timeout for it.
        for _ in range(20):
            session.run(104000000);frame=session.shot()
            if matches(frame,SAFE):break
        else:raise StorageError('Firmware did not confirm safe removal. MMC remains mounted.')

def swap_card(session,card,settings):
    """Another card into a running QD, or with None none, out of sight of its
    screen. A StorageError means the old card is still in. Returns None or, when
    the slot is empty now, why the new card did not go in."""
    fitted,inserted,powered,detached,writeprotected=status(session)
    if detached:raise StorageError('The card is open in Browse.')
    if inserted or card:
        wait=HOME if inserted and not writeprotected else EARLY
        while session.ticks-session.booted<wait:session.run(SECOND//4);session.ticks+=SECOND//4
    if inserted:
        try:release(session,writeprotected)
        except StorageError:
            if session.proc.poll() is not None:raise
            raise StorageError('The phone is still using this MMC, so it was left in.\n\nClose the game first. Then press Power, choose "Remove mem. card", and try again.')
        session.command('card close');session.card=None;session.run(SECOND*3//2)
        for _ in range(20): # until its notice is gone
            if not matches(session.shot(),SAFE):break
            session.run(SECOND//4)
    if not card:return None
    try:
        for name,value in settings.items():session.command(f'card set {name} {value}')
        session.command('card open '+str(card))
    except StorageError as problem:
        if session.proc.poll() is not None:raise
        return re.sub('^ERROR ','',str(problem))
    session.card=card;session.card_rw=settings['ITERUM_CARD_MODE']=='rw';session.card_settings=dict(settings)
    session.run(300000000)

def remount(session,settings):
    """Take the card out through the phone's own menu, change how it is read
    ({ITERUM_CARD_*: value}) and put it back. Returns None or, when the card
    could only go back in as it was, the reason."""
    before=session.card_settings
    safe_eject(session)
    try:
        for name,value in settings.items():session.command(f'card set {name} {value}')
        reinsert(session)
    except StorageError as problem:
        if session.proc.poll() is not None or not status(session)[3]:raise
        for name,value in before.items():
            try:session.command(f'card set {name} {value}')
            except StorageError:break # executable from before v0.28: nothing was changed
        reinsert(session);return str(problem)
    session.card_settings=dict(settings);session.card_rw=settings['ITERUM_CARD_MODE']=='rw'

def reinsert(session):
    fitted,inserted,powered,detached,writeprotected=status(session)
    if detached:session.command('card browse-insert')
    state=status(session)
    if state[3] or not state[1]:raise StorageError('Card remains removed; retry after closing the other editor')
    # Give native firmware time to detect the physical insertion and refresh E.
    session.run(300000000)
