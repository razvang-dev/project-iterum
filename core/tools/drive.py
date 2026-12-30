#!/usr/bin/env python3
"""Drive ITERUM's live control mode (ITERUM_CONTROL=1) from a script.

The emulator, started with ITERUM_CONTROL=1, reads one command per line on
stdin and prints "OK <ticks>" / "ERROR <msg>" / "READY" / "LIMIT" on stdout.
Commands:
  run TICKS            run TICKS instructions (not board ticks)
  key NAME [TICKS]     tap a key (duration in board ticks; default ~0.15 s)
  hold NAME / release NAME
  card eject | insert  remove / insert the memory card (QD only)
  oc MULTIPLIER        set the virtual CPU multiplier, 1..64 (1 = stock)
  mark                 log CPU cycles, panel writes, OC factor and board ticks
  shot FILE.ppm        write the current 176x208 framebuffer (with the LCD filter)
  quit
Keys: up down left right select lsk rsk send end menu clear edit power 0-9 star hash

Usage:
  tools/drive.py rh29 MCU_IMAGE PPM_IMAGE CMDFILE [extra env=val ...]
where CMDFILE has one command per line (blank lines and #comments ignored).
Pass ITERUM_* options as env=val arguments, e.g. ITERUM_CARD=card.img ITERUM_CARD_MODE=rw.
"""
import os, subprocess, sys

def main():
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    board, mcu, ppm, cmdfile = sys.argv[1:5]
    env = dict(os.environ, ITERUM_CONTROL="1")
    for kv in sys.argv[5:]:
        k, _, v = kv.partition("="); env[k] = v
    cmds = [l.strip() for l in open(cmdfile) if l.strip() and not l.startswith("#")]
    exe = os.path.join(os.path.dirname(__file__), "..", "build", "iterum")
    p = subprocess.Popen([exe, board, mcu, ppm, "/tmp/iterum_drive.dec", "900000000000",
                          "bringup", "/tmp/iterum_drive.ppm", "lcd", "3", "60", "40"],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=env)
    def wait():
        for line in p.stdout:
            if line.startswith(("OK", "ERROR", "READY", "LIMIT", "STRICT", "POWER")):
                print(line.strip()); return line
        return ""
    wait()  # READY
    for c in cmds:
        p.stdin.write(c + "\n"); p.stdin.flush()
        if wait().startswith(("LIMIT", "STRICT", "POWER")): break
    p.stdin.write("quit\n"); p.stdin.flush(); p.wait()

if __name__ == "__main__":
    main()
