#!/usr/bin/env python3
"""Verify independent MMC selection with user-supplied firmware and optional retail dumps.
Creates temporary images only. No guest instructions or retail game launch.
"""
import argparse
import hashlib
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys
import tempfile
import zipfile

BASE = Path(__file__).resolve().parent.parent
BOARDS = {
    "nem4": ("nem440.3c1", "nem440.326"),
    "rh29": ("RH2941.0C1", "RH2941.026"),
}
ENV = {k: v for k, v in os.environ.items() if not k.startswith("ITERUM_")}
ENV["ITERUM_FRESH"]="1"

def build(tree, image, size=8):
    subprocess.run([sys.executable, str(BASE/"tools/make_card.py"), "build",
                    str(tree), str(image), str(size)], env=ENV, check=True, capture_output=True)

def unpack(archive, tree):
    # The supplied archives have one top-level game directory. Refuse
    # unsafe member paths and extract only inside the disposable test tree.
    with zipfile.ZipFile(archive) as z:
        for entry in z.infolist():
            parts = PurePosixPath(entry.filename).parts
            if not parts or any(p in {"", ".", "..", "/"} or "\\" in p or ":" in p for p in parts):
                raise ValueError("unsafe ZIP member")
            if len(parts) < 2:
                continue
            path = tree.joinpath(*parts[1:])
            if entry.is_dir():
                path.mkdir(parents=True, exist_ok=True)
            else:
                path.parent.mkdir(parents=True, exist_ok=True)
                with z.open(entry) as src, path.open("wb") as dst:
                    shutil.copyfileobj(src, dst)

def mount(args, image, settings=None, error=None):
    env = dict(ENV, ITERUM_CARD=str(image), **(settings or {}))
    result = subprocess.run(args, env=env, capture_output=True, text=True)
    if error:
        assert result.returncode != 0 and error in result.stderr, result.stderr
        return ""
    assert result.returncode == 0, result.stderr
    assert "retired=0 " in result.stdout, "guest executed unexpectedly"
    return next(s for s in result.stderr.splitlines() if s.startswith("CARD ID:"))

def raw(line):
    return line.split("; raw CID ")[-1].replace(" ", "")

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--firmware-dir", type=Path, required=True)
    parser.add_argument("--glimmerati-zip", type=Path)
    parser.add_argument("--mhp-zip", type=Path)
    ns = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="iterum-mmc-") as d:
        tmp = Path(d)
        tree = tmp/"ordinary"
        tree.mkdir()
        (tree/"sample.txt").write_text("ordinary card A")
        image = tmp/"ordinary.img"
        build(tree, image)
        clone = tmp/"ordinary-copy.img"
        shutil.copyfile(image, clone)
        changed = tmp/"different.img"
        (tree/"sample.txt").write_text("ordinary card B")
        build(tree, changed)
        before = sha(image)
        same_cid = None
        for board, (mcu, ppm) in BOARDS.items():
            args = [str(BASE/"build/iterum"), board, str(ns.firmware_dir/mcu),
                    str(ns.firmware_dir/ppm), str(tmp/(board+".dec")), "0", "bringup"]
            a = mount(args, image)
            b = mount(args, clone)
            c = mount(args, changed)
            assert "ordinary synthetic CID" in a and raw(a) == raw(b) and raw(a) != raw(c)
            assert same_cid is None or raw(a) == same_cid
            same_cid = raw(a)
            assert not Path(str(image)+".iterum-cid").exists(), "readonly mount wrote identity state"
            print(board, "ordinary same/different image and readonly checks PASS")
            writable = tmp/(board+"-writable.img")
            shutil.copyfile(image, writable)
            first = mount(args, writable, {"ITERUM_CARD_MODE": "rw"})
            sidecar = Path(str(writable)+".iterum-cid")
            assert sidecar.is_file()
            # Simulate altered media contents between runs. A retained sidecar
            # represents the same physical emulator card, not a new card.
            with writable.open("r+b") as f:
                f.seek(-1, os.SEEK_END)
                f.write(b"\xa5")
            second = mount(args, writable, {"ITERUM_CARD_MODE": "rw"})
            third = mount(args, writable)
            assert raw(first)==raw(second)==raw(third) and "persistent identity" in second
            print(board, "writable synthetic identity persistence PASS")
        assert sha(image)==before, "readonly image changed"
        for archive, expected, kind in (
            (ns.glimmerati_zip,"070004000b24184a6c0100c605075817","automatic ECP CID"),
            (ns.mhp_zip,"160004000b7fd97f8001123456785737","non-ECP CID"),
        ):
            if not archive:
                continue
            is_ecp=kind=="automatic ECP CID"
            dest=tmp/("ecp-game" if is_ecp else "non-ecp-game")
            dest.mkdir()
            unpack(archive,dest)
            retail=tmp/(archive.stem+".img")
            # Size from unpacked input; FAT16 has space overhead.
            bytes_total=sum(p.stat().st_size for p in dest.rglob("*") if p.is_file())
            size=8
            while size*(1<<20)<bytes_total+(4<<20): size*=2
            build(dest,retail,size)
            before=sha(retail)
            unnamed=tmp/(dest.name+".img")
            shutil.copyfile(retail,unnamed)
            unnamed_before=sha(unnamed)
            for board,(mcu,ppm) in BOARDS.items():
                args=[str(BASE/"build/iterum"),board,str(ns.firmware_dir/mcu),
                      str(ns.firmware_dir/ppm),str(tmp/(board+".dec")),"0","bringup"]
                selected=mount(args,retail)
                assert kind in selected and raw(selected)==expected,selected
                assert not Path(str(retail)+".iterum-recovered-cid").exists()
                if not is_ecp:
                    assert "manufacturer corrected" in selected
                else:
                    automatic=mount(args,unnamed)
                    assert raw(automatic)[0:18]==expected[0:18] and "verified manufacturer" in automatic
                    assert not Path(str(unnamed)+".iterum-recovered-cid").exists()
                print(board,kind,"actual retail dump named CID checks PASS")
            # For Glimmerati, use ONLY the original nokia.dat and qualified
            # firmware, not the ECP data or archive filename. For MHP, use
            # the complete unlabelled non-ECP retail image.
            if is_ecp:
                digest_tree=tmp/"digest-only"
                digest_tree.mkdir()
                shutil.copyfile(dest/"nokia.dat",digest_tree/"nokia.dat")
                target=tmp/"glim-digest-only.img"
                build(digest_tree,target)
            else:
                target=unnamed
            target_before=sha(target)
            cache=Path(str(target)+".iterum-recovered-cid")
            assert not cache.exists()
            recovered=None
            for idx,(board,(mcu,ppm)) in enumerate(BOARDS.items()):
                args=[str(BASE/"build/iterum"),board,str(ns.firmware_dir/mcu),
                      str(ns.firmware_dir/ppm),str(tmp/(board+".dec")),"0","bringup"]
                settings={} if idx==0 else {"ITERUM_CARD_RECOVERY":"0"}
                if idx==0:
                    print(board,kind,"starting independent digest-only recovery",flush=True)
                selected=mount(args,target,settings)
                assert raw(selected)[0:18]==expected[0:18],selected
                if idx==0:
                    assert "recovered from nokia.dat" in selected and cache.is_file()
                    recovered=raw(selected)
                    print(board,kind,selected,flush=True)
                else:
                    assert "verified digest cache" in selected and raw(selected)==recovered,selected
                    print(board,kind,"verified cache reused with search disabled PASS")
                manual=mount(args,target,{"ITERUM_CARD_CID_ENABLED":"1","ITERUM_CARD_CID":expected})
                assert raw(manual)==expected and "nokia.dat verified" in manual
            original_cache=cache.read_text()
            lines=original_cache.splitlines()
            lines[1]=("0" if lines[1][0]!="0" else "1")+lines[1][1:]
            cache.write_text("\n".join(lines)+"\n")
            mount(args,target,{"ITERUM_CARD_RECOVERY":"0"},error="non-ECP nokia.dat identity unresolved")
            cache.write_text(original_cache)
            assert sha(target)==target_before and sha(retail)==before and sha(unnamed)==unnamed_before
            print(kind,"stale cache rejected; all raw images unchanged PASS")
        print("MMC selection validation PASS; no guest instructions executed")

if __name__=="__main__":
    main()
