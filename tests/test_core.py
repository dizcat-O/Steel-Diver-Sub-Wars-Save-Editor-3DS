"""Cross-check source/save.c (built as tests/save_cli.exe) against an independent Python model of the format.

The Python side re-implements the format from docs/SAVE_FORMAT.md only (zlib.crc32 for the checksum), so a
bug in the C parser/writer or in the format understanding shows up as a mismatch.
"""
import os
import random
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
EXE = HERE / "save_cli.exe"


def build_save(ints, arrs, version=27):
    body = struct.pack("<III", version, len(ints), len(arrs))
    for k, v in ints:
        body += k.encode() + b"\0" + struct.pack("<i", v)
    for k, a in arrs:
        body += k.encode() + b"\0" + struct.pack("<I", len(a)) + b"".join(struct.pack("<i", x) for x in a)
    return struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF) + body


def parse_save(b):
    crc, = struct.unpack_from("<I", b, 0)
    assert zlib.crc32(b[4:]) & 0xFFFFFFFF == crc, "crc"
    ver, ni, na = struct.unpack_from("<III", b, 4)
    p = 16
    ints, arrs = [], []
    for _ in range(ni):
        e = b.index(b"\0", p)
        k = b[p:e].decode()
        v, = struct.unpack_from("<i", b, e + 1)
        ints.append((k, v))
        p = e + 5
    for _ in range(na):
        e = b.index(b"\0", p)
        k = b[p:e].decode()
        n, = struct.unpack_from("<I", b, e + 1)
        a = list(struct.unpack_from("<%di" % n, b, e + 5))
        arrs.append((k, a))
        p = e + 5 + 4 * n
    assert p == len(b), "trailing bytes"
    return ver, ints, arrs


def run(inp, out, *ops):
    r = subprocess.run([str(EXE), str(inp), str(out), *ops], capture_output=True, text=True)
    return r.returncode, r.stdout.strip()


def sample_save(rng, n_cards=40):
    ints, arrs = [], []
    ints += [("save.multi.points", 12345), ("save.multi.wins", 7), ("save.multi.games", 20), ("save.sub.play.time", 99999),
             ("save.sub.gyroenabled", 1), ("save.single.playcount", 5), ("save.multi.numcards", n_cards)]
    for s in range(3):
        for l in range(4):
            ints += [(f"save.single.s{s}.l{l}.playcount", rng.randint(0, 9)), (f"save.single.stage{s}.level{l}.time", rng.randint(1000, 99999)),
                     (f"save.single.stage{s}.medal[{l}]", rng.randint(0, 3))]
    for c in range(n_cards):
        for f in ("id", "pid", "games", "wins", "points", "favorite"):
            ints.append((f"save.multi.card{c:03d}.{f}", rng.randint(-5, 100000)))
    for t in range(39):
        ints.append((f"save.sub.type{t}.games", rng.randint(0, 50)))
    arrs += [("save.sub.unlock", [rng.randint(0, 1) for _ in range(23)]), ("save.sub.unlock2", [rng.randint(0, 1) for _ in range(36)]),
             ("save.sub.owned", [rng.randint(0, 1) for _ in range(36)]), ("save.p3.sub.unlock", [0, 0, 0]),
             ("save.sub.crew.unlock", [rng.randint(0, 1) for _ in range(32)]), ("save.sub.pattern.unlock", [1] * 60)]
    return ints, arrs


def main():
    if not EXE.exists():
        print("build tests/save_cli.exe first"); return 2
    rng = random.Random(1234)
    tmp = Path(tempfile.mkdtemp())
    fails = 0

    def check(name, cond, extra=""):
        nonlocal fails
        if not cond:
            fails += 1
            print("FAIL", name, extra)
        else:
            print("ok  ", name)

    # 1. identity round trip on several random saves (byte exact)
    for i in range(5):
        ints, arrs = sample_save(rng, n_cards=rng.randint(0, 200))
        src = tmp / f"in{i}.sav"; dst = tmp / f"out{i}.sav"
        src.write_bytes(build_save(ints, arrs))
        rc, out = run(src, dst)
        check(f"roundtrip #{i} ({len(ints)} ints)", rc == 0 and dst.read_bytes() == src.read_bytes(), out)

    # 2. edits: apply the same operations in the Python model and compare the semantic content
    ints, arrs = sample_save(rng, 30)
    src = tmp / "edit.sav"; dst = tmp / "edit_out.sav"
    src.write_bytes(build_save(ints, arrs))
    ops = ["seti:save.multi.points=999999", "seti:save.new.key=-77", "seta:save.sub.unlock2:5=1", "seta:save.sub.owned:50=3",
           "seta:save.brand.new:4=9", "deli:save.multi.wins", "dela:save.p3.sub.unlock", "resize:save.sub.crew.unlock=40",
           "resize:save.sub.pattern.unlock=10"]
    rc, out = run(src, dst, *ops)
    check("edit ops accepted", rc == 0, out)
    ver, gi, ga = parse_save(dst.read_bytes())
    mi = dict(ints); ma = {k: list(v) for k, v in arrs}
    mi["save.multi.points"] = 999999; mi["save.new.key"] = -77
    ma["save.sub.unlock2"][5] = 1
    ma["save.sub.owned"] += [0] * (51 - len(ma["save.sub.owned"])); ma["save.sub.owned"][50] = 3
    ma["save.brand.new"] = [0, 0, 0, 0, 9]
    del mi["save.multi.wins"]; del ma["save.p3.sub.unlock"]
    ma["save.sub.crew.unlock"] += [0] * 8
    ma["save.sub.pattern.unlock"] = ma["save.sub.pattern.unlock"][:10]
    check("edit result ints", dict(gi) == mi, str(set(dict(gi).items()) ^ set(mi.items()))[:200])
    check("edit result arrays", {k: v for k, v in ga} == ma)
    check("version kept", ver == 27)

    # 3. error handling
    good = build_save(*sample_save(rng, 5))
    bad = bytearray(good); bad[40] ^= 0xFF
    p = tmp / "bad.sav"; p.write_bytes(bytes(bad))
    rc, out = run(p, tmp / "x.sav")
    check("corrupt byte -> crc error", rc == 1 and out == "err=2", out)
    p.write_bytes(good[:10])
    rc, out = run(p, tmp / "x.sav")
    check("short file -> err 1", rc == 1 and out == "err=1", out)
    trunc = good[:-6]
    body = trunc[4:]
    p.write_bytes(struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF) + body)   # valid crc but truncated records
    rc, out = run(p, tmp / "x.sav")
    check("truncated records -> err 3", rc == 1 and out == "err=3", out)

    # 4. a big save (many cards) still fits and round-trips
    ints, arrs = sample_save(rng, 700)
    p = tmp / "big.sav"; p.write_bytes(build_save(ints, arrs))
    rc, out = run(p, tmp / "bigout.sav")
    check(f"big save {len(ints)} ints", rc == 0 and (tmp / "bigout.sav").read_bytes() == p.read_bytes(), out)

    # 5. empty save
    p = tmp / "empty.sav"; p.write_bytes(build_save([], []))
    rc, out = run(p, tmp / "emptyout.sav")
    check("empty save", rc == 0 and (tmp / "emptyout.sav").read_bytes() == p.read_bytes(), out)

    print("FAILED" if fails else "ALL PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
