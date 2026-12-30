"""Nokia's two resets. The code is dialed on the phone's home screen; the phone
asks whether to go on and for its lock code (12345 unless changed), as always."""
from qd_swap import matches,HOME,SECOND
from storage_client import StorageError

SETTINGS='*#7780#'   # settings back to their original values, everything else stays
EVERYTHING='*#7370#' # the phone formats its own memory
# "Restore all original device settings?", the same on both phones.
ASKS=(8,96,100,74,'69c27fa955eec7bf8012adb15e7e75a692814c6bf64b62574ba6426508357ca6')
NAMES={'*':'star','#':'hash'}

def top(ppm):
    """How bright the top of the screen is: the phone fades it behind a question, in any language."""
    raw=ppm.split(b'\n',3)[3][:176*13*3];return sum(raw)/len(raw)

def dial(session,code):
    def run(ticks):session.run(int(ticks));session.ticks+=int(ticks)
    def key(name,after):session.command('hold '+name);run(.06*SECOND);session.command('release '+name);run(after)
    while session.ticks-session.booted<HOME:run(SECOND//4)
    for wait in (3,6,12): # a game that is loading takes its time to close
        key('end',wait*SECOND)
        for c in code:before=top(session.shot());key(NAMES.get(c,c),SECOND/4)
        for _ in range(16):
            frame=session.shot()
            if matches(frame,ASKS) or top(frame)>before+8:return
            run(SECOND//4)
    key('end',SECOND)
    raise StorageError('The phone did not ask to reset. Finish what is open on it, go to its home screen and try again.')
