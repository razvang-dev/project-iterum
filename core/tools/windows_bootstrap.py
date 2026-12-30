"""Windowed ITERUM entry point for the bundled private interpreter."""
from pathlib import Path
import os
import sys
import traceback

def main():
    # pythonw has no console streams, but card tools and Tk's error reporter
    # can print; direct them to a local startup log rather than losing errors.
    runtime=Path(sys.executable).resolve().parent
    os.environ['TCL_LIBRARY']=str(runtime/'tcl/tcl8.6')
    os.environ['TK_LIBRARY']=str(runtime/'tcl/tk8.6')
    logdir=Path(os.getenv('LOCALAPPDATA') or Path.home())/'ITERUM'
    logdir.mkdir(parents=True,exist_ok=True)
    with (logdir/'windows-launcher.log').open('w',encoding='utf-8',buffering=1) as log:
        sys.stdout=log
        sys.stderr=log
        try:
            from iterum_launcher import Launcher
            Launcher().mainloop()
        except BaseException:
            traceback.print_exc(file=log)
            import ctypes
            ctypes.windll.user32.MessageBoxW(None,
                'ITERUM could not start. Details are in '+str(logdir/'windows-launcher.log'),
                'Project ITERUM',0x10)
            return 1
    return 0

if __name__=='__main__':
    raise SystemExit(main())
