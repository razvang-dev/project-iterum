#!/usr/bin/env python3
"""Validate mount-only identity selection with synthetic data and user-supplied firmware.
No game files or card images are modified. No game launch is claimed.
Run after make all; use --firmware-dir to locate the qualified firmware files.
"""
from pathlib import Path
import argparse
import hashlib
import os
import struct
import subprocess
import sys
import tempfile

base = Path(__file__).resolve().parent.parent
boards = {
    "nem4": ("nem440.3c1", "nem440.326", 0x313fb0),
    "rh29": ("RH2941.0C1", "RH2941.026", 0x30de98),
}
token = bytes.fromhex("0004000b37d817d8")
plaintext = bytes.fromhex("b21fb05a037fa17dba27b8620b87a985")
manual = "070004000B24184A6C0100C605075817"

def run(args, env=None):
    return subprocess.run(args, env=env, check=True, text=True, capture_output=True).stdout

def make_fixture(root, keys):
    game = root / "system" / "apps" / "fixture"
    game.mkdir(parents=True)
    b = bytearray(0x2807c)
    struct.pack_into(">II", b, 0, 0x11223344, 2)
    struct.pack_into(">I", b, 12, 12)
    b[16:28] = b"WBAESDecrypt"
    b[48:61] = b"Standard_Beta"
    for r in range(9):
        for p in range(16):
            for v in range(256):
                struct.pack_into(">I", b, 0x74+4*((r*16+p)*256+v), v << (24-8*(p%4)))
    for p in range(16):
        for v in range(256):
            struct.pack_into(">I", b, 0x24078+4*(p*256+v), v)
    for lo, hi in ((0x74, 0x24074), (0x24078, 0x28078)):
        checksum = sum(struct.unpack_from(">I", b, k)[0] for k in range(lo, hi, 4))
        struct.pack_into(">I", b, hi, checksum & 0xffffffff)
    perm = (0,13,10,7,4,1,14,11,8,5,2,15,12,9,6,3)
    encrypted = bytearray(16)
    for i, v in enumerate(plaintext):
        pos = i
        for _ in range(10):
            pos = perm[pos]
        encrypted[pos] = v
    (game / "nc.dat").write_bytes(encrypted)
    (game / "cwivenc.dat").write_bytes(b)
    for name in ("cis.dat", "cwp.dat"):
        (game / name).write_bytes(b"synthetic test")
    # E32 identification only. This is deliberately not runnable game code.
    app = bytearray(64)
    struct.pack_into("<I", app, 0, 0x10000079)
    app[16:20] = b"EPOC"
    (game / "fixture.app").write_bytes(app)
    offset = 12*(token[-1] & 0x7f)
    (root / "nokia.dat").write_bytes(hashlib.sha1(bytes([7])+token[2:]+keys[offset:offset+9]).digest())

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--firmware-dir", type=Path, default=base.parent/"upload",
                        help="Directory containing the four qualified NEM-4 and RH-29 MCU/PPM files")
    args = parser.parse_args()
    firmware_dir = args.firmware_dir.resolve()
    # Avoid inheriting settings from the caller, including flash state.
    clean_env = {k:v for k,v in os.environ.items() if not k.startswith("ITERUM_")}
    clean_env["ITERUM_FRESH"] = "1"
    binary = str(base / "build" / "iterum")
    with tempfile.TemporaryDirectory(prefix="iterum-ecp-") as temp:
        temp = Path(temp)
        common = {}
        keys = None
        for board, (mcu, ppm, offset) in boards.items():
            args = [binary, board, str(firmware_dir/mcu), str(firmware_dir/ppm)]
            decoded = temp / (board + ".bin")
            run(args + [str(decoded)], clean_env)
            with decoded.open("rb") as f:
                f.seek(offset)
                table = f.read(1536)
            assert len(table) == 1536
            assert keys is None or keys == table, "firmware key tables differ"
            keys = table
            common[board] = args + [str(decoded), "0", "bringup"]
        print("Qualified NEM-4 and RH-29 card key tables match")
        tree, image = temp/"tree", temp/"card.img"
        make_fixture(tree, keys)
        run([sys.executable, str(base/"tools"/"make_card.py"), "build", str(tree), str(image), "8"], clean_env)
        before = hashlib.sha256(image.read_bytes()).digest()
        passed = 0
        for board, args in common.items():
            # Test actual CLI behaviour, including the default with no toggle.
            cases = (
                ("default", {}, True),
                ("disabled-saved", {"ITERUM_CARD_CID_ENABLED": "0", "ITERUM_CARD_CID": manual}, True),
                ("disabled-invalid", {"ITERUM_CARD_CID_ENABLED": "0", "ITERUM_CARD_CID": "invalid"}, True),
                ("enabled-empty", {"ITERUM_CARD_CID_ENABLED": "1", "ITERUM_CARD_CID": ""}, True),
                ("manual", {"ITERUM_CARD_CID_ENABLED": "1", "ITERUM_CARD_CID": manual}, False),
            )
            for name, settings, automatic in cases:
                env = dict(clean_env, ITERUM_CARD=str(image), ITERUM_CARD_MODE="ro", **settings)
                result = subprocess.run(args, env=env, check=True, text=True, capture_output=True)
                line = next(s for s in result.stderr.splitlines() if s.startswith("CARD ID:"))
                if automatic:
                    assert "automatic ECP CID" in line and "verified manufacturer 07" in line
                    assert "raw CID 07 00 04 00 0b 37 d8 17 d8 01 00 00 00 01 c9 09" in line
                else:
                    assert "manual CID" in line and "raw CID "+bytes.fromhex(manual).hex(" ") in line
                assert "retired=0 " in result.stdout, "mount smoke executed guest instructions"
                print(board, name, "PASS")
                passed += 1
            for name, settings, expected in (
                ("invalid-enabled", {"ITERUM_CARD_CID_ENABLED": "1", "ITERUM_CARD_CID": "invalid"}, "CID must be 16 bytes"),
                ("invalid-toggle", {"ITERUM_CARD_CID_ENABLED": "2"}, "ITERUM_CARD_CID_ENABLED must be 0 or 1"),
            ):
                env = dict(clean_env, ITERUM_CARD=str(image), ITERUM_CARD_MODE="ro", **settings)
                result = subprocess.run(args, env=env, text=True, capture_output=True)
                assert result.returncode != 0 and expected in result.stderr
                print(board, name, "PASS")
                passed += 1
        assert hashlib.sha256(image.read_bytes()).digest() == before
        print(f"{passed} mount smoke checks passed; original image unchanged; 0 guest instructions")
if __name__ == "__main__":
    main()
