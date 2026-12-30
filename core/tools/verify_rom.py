#!/usr/bin/env python3
"""Independently validate the stock firmware's bootstrap digest table."""
import argparse, hashlib, pathlib, struct
p=argparse.ArgumentParser()
p.add_argument("model",choices=["nem4","rh29","rh47"])
p.add_argument("image",type=pathlib.Path)
a=p.parse_args()
b=a.image.read_bytes()
assert len(b)==0x1800000,"wrong flash image size"
# The ROM as mapped at 0x50000000: chip 0 without its last MiB, the lower
# half of chip 1, chip 2 (NEM-4), then chip 0's last MiB.
if a.model=="nem4": view=b[:0x700000]+b[0x800000:0xc00000]+b[0x1000000:0x1800000]+b[0x700000:0x7f0000]
else: view=b[:0xf00000]+b[0x1000000:0x1400000]+b[0xf00000:0xff0000]
base=0x50000000
for title,off in [("PPM",0x8f00),("MCU",0x8f18)]:
    start,end=struct.unpack_from("<II",b,off)
    if title=="PPM" and start==end==0xffffffff:
        print(title,"none (languages in the MCU image)");continue
    assert base<=start<=end<base+len(view),"bad digest range"
    expected=b[off+8:off+24].hex()
    actual=hashlib.md5(view[start-base:end-base+1]).hexdigest()
    print(title,actual,"PASS" if actual==expected else "FAIL")
    assert actual==expected,"stock digest mismatch"
