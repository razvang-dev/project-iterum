#!/usr/bin/env python3
"""Compares the CPU's fast lane with the exact path, instruction by instruction
counters and final state. Needs firmware, so "make test" does not run it.

  python3 tests/fast_lane_test.py nem4|rh29|rh47 MCU PPM [TICKS] [--card IMAGE] [--oc N]
"""
import argparse, os, re, shutil, subprocess, sys, tempfile, time
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
COUNTERS = ('DIGEST', 'instructions', 'idle_skipped', 'irq_entries', 'icache_misses', 'dcache_misses', 'write_backs', 'STATS')


def run(core, a, plain):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        env = {k: v for k, v in os.environ.items() if not k.startswith('ITERUM_')}
        env.update(ITERUM_CONTROL='1', ITERUM_RTC_MODE='deterministic', ITERUM_STATE_DIR=str(Path(d, 'state')), ITERUM_OC=str(a.oc))
        if plain: env['ITERUM_NO_FAST_LANE'] = '1'
        if a.card: env['ITERUM_CARD'] = shutil.copy(a.card, Path(d, 'card.img'))
        ticks = a.ticks; half = ticks // 2
        script = f'run {half}\nkey menu\nrun {ticks - half}\nstats\nquit\n'
        t = time.time()
        p = subprocess.run([*core, a.board, a.mcu, a.ppm, str(Path(d, 'rom')), '3500000000000000', 'bringup'], input=script, env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
        t = time.time() - t
    found = {}
    for name in COUNTERS:
        m = re.search(rf'\b{name}[ =](.+?)(?=\s\w+=|\r?\n|$)', p.stdout)
        if m: found[name] = m.group(1).strip()
    return found, t


def main():
    p = argparse.ArgumentParser()
    p.add_argument('board', choices=('nem4', 'rh29', 'rh47')); p.add_argument('mcu'); p.add_argument('ppm')
    p.add_argument('ticks', nargs='?', type=int, default=3_000_000_000)
    p.add_argument('--card'); p.add_argument('--oc', type=int, default=1); p.add_argument('--core', nargs='+', default=[str(HERE / 'build/iterum')])
    a = p.parse_args()
    quick, tq = run(a.core, a, False); exact, te = run(a.core, a, True)
    if 'DIGEST' not in exact or 'instructions' not in exact: sys.exit('The core did not finish.')
    wrong = [n for n in COUNTERS if quick.get(n) != exact.get(n)]
    for n in wrong: print(f'{n}: fast {quick.get(n)}, exact {exact.get(n)}')
    print(f"{a.board}: {'DIFFERENT' if wrong else 'identical'}, {exact['instructions']} instructions, digest {quick.get('DIGEST')}, fast {tq:.1f} s, exact {te:.1f} s")
    sys.exit(bool(wrong))


if __name__ == '__main__': main()
