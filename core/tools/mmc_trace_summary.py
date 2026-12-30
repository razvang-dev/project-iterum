#!/usr/bin/env python3
"""Summarize low-level ITERUM_TRACE_MMC text without touching card data."""
import argparse
import collections
import json
import re
# MMC R1 error flags: range/address/block/erase/WP, lock/unlock failure,
# CRC/illegal/correction/controller/general/under/overrun/CID/skip and switch.
# CARD_IS_LOCKED and current-state/ready/app-command bits are status, not errors.
R1_ERRORS = 0xfdff8080

def summarize(path):
    counts=collections.Counter()
    writes=collections.Counter()
    errors=collections.Counter()
    erase=0
    first,last=None,None
    with open(path,encoding='utf-8',errors='replace') as f:
        for line in f:
            m=re.match(r'MMC CMD(\d+) arg=([0-9a-f]+) r1=([0-9a-f]+|long|none) state=(\d+) busy=(\d+) tick=(\d+)',line)
            if m:
                cmd,arg,r1,_,_,tick=m.groups()
                i=int(cmd); t=int(tick)
                counts[cmd]+=1
                if first is None:first=t
                last=t
                if i in (24,25) and r1 not in ('none','long') and not int(r1,16)&R1_ERRORS:
                    writes[i]+=1
                if r1 not in ('none','long') and i not in (1,2,9,10) and int(r1,16)&R1_ERRORS:
                    errors[cmd]+=1
            if line.startswith('MMC ERASE completed'):erase+=1
    return dict(command_counts=dict(counts),write_command_counts=dict(writes),r1_error_counts=dict(errors),
                completed_erases=erase,first_command_tick=first,last_command_tick=last)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('trace')
    print(json.dumps(summarize(p.parse_args().trace),indent=2))
