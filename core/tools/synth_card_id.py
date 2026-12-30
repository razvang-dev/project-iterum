#!/usr/bin/env python3
"""Make a non-ECP game card bootable without its real MMC-ID.

The N-Gage loader (GD1ENG.DLL -> ENOS) checks the card's nokia.dat against the
card's CID: nokia.dat must equal SHA-1(CID[0], CID[3:8], K[CID[8]&0x7F]) where K
is the ENOS key table in the phone firmware. If they disagree the phone shuts
its apps down and restarts.

A non-ECP game never looks at the CID itself, so for a card the phone otherwise
rejects (a dump with no nokia.dat, or one whose real CID we can't read without
special MMC hardware) we mint a synthetic-but-consistent pair: a structurally
valid CID and the nokia.dat that matches it. The loader check then passes and
the game runs. This does NOT defeat game copy protection (non-ECP games have
none); it satisfies the phone's generic card-identity gate. It is NOT valid for
ECP titles, which demand their own protected CID.

  synth_card_id.py FLASH_DUMP GAME_FOLDER [--cid HEX30]

FLASH_DUMP is a decompressed flash image (the emulator's Image::dump output).
Writes GAME_FOLDER/nokia.dat and prints the manual CID override settings.
"""
import sys, hashlib, os

def crc7(b):
    c = 0
    for x in b:
        for i in range(7, -1, -1):
            f = ((c >> 6) ^ (x >> i)) & 1
            c = ((c << 1) & 127) ^ (9 if f else 0)
    return c

KEY_COUNT, KEY_BYTES, KEY_STEP = 128, 9, 12
def is_key_table(p):
    if len(p) < KEY_COUNT * KEY_STEP: return False
    for i in range(KEY_COUNT):
        e = p[KEY_STEP*i:KEY_STEP*i+KEY_STEP]
        if e[9] or e[10] or e[11]: return False
        if all(e[j] == e[0] for j in range(1, KEY_BYTES)): return False
    return True

def find_table(flash):
    off = 0x313FB0
    if is_key_table(flash[off:off+KEY_COUNT*KEY_STEP]): return off
    at = 0
    while at + KEY_COUNT*KEY_STEP <= min(len(flash), 0x1000000):
        if is_key_table(flash[at:at+KEY_COUNT*KEY_STEP]): return at
        at += 4
    raise SystemExit("no ENOS key table found in the flash dump")

def main():
    args = sys.argv[1:]
    cid_override = None
    if "--cid" in args:
        i = args.index("--cid"); cid_override = args[i+1].replace("-", "").replace(" ", ""); del args[i:i+2]
    flash_path, folder = args[0], args[1]
    flash = open(flash_path, "rb").read()
    at = find_table(flash)

    cid = bytearray(16)
    if cid_override:
        assert len(cid_override) in (30, 32), "CID must be 30 or 32 hex digits"
        cid[:15] = bytes.fromhex(cid_override[:30])
    else:
        # A clearly-synthetic, structurally valid CID. PNM = "ITERUM".
        cid[0] = 0x06                 # MID
        cid[1], cid[2] = 0x00, 0x04   # OID
        cid[3:9] = b"ITERUM"          # PNM (bytes 3-8)
        cid[9] = 0x10                 # PRV
        cid[10:14] = bytes([0x00, 0x00, 0x00, 0x01])  # PSN
        cid[14] = 0x21                # MDT
    cid[15] = (crc7(cid[:15]) << 1) | 1

    idx = cid[8] & 0x7F
    key = flash[at + KEY_STEP*idx : at + KEY_STEP*idx + KEY_BYTES]
    nokia = hashlib.sha1(bytes([cid[0]]) + bytes(cid[3:9]) + key).digest()

    out = os.path.join(folder, "nokia.dat")
    with open(out, "wb") as f: f.write(nokia)
    print(f"key table at {hex(at)}, key[{idx}]={key.hex()}")
    print(f"wrote {out} = {nokia.hex()}")
    print("ITERUM_CARD_CID_ENABLED=1")
    print(f"ITERUM_CARD_CID={bytes(cid).hex()}")

if __name__ == "__main__":
    main()
