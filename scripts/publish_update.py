"""Publish the built CIA for the in-app updater: copies it to update/ and writes update/app.json.

  python scripts/publish_update.py "Short release notes"

The version comes from the Makefile (VERSION_MAJOR/MINOR/MICRO). Bump it before each release: the console refuses to install a
CIA that is not newer than the installed one. Commit and push update/ afterwards (the app reads it from the main branch).
"""
import hashlib, json, re, shutil, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RAW = "https://raw.githubusercontent.com/dizcat-O/Steel-Diver-Sub-Wars-Save-Editor-3DS/main/"
mk = (ROOT / "Makefile").read_text()
ver = ".".join(re.search(rf"VERSION_{p}\s*:=\s*(\d+)", mk).group(1) for p in ("MAJOR", "MINOR", "MICRO"))
dst = ROOT / "update" / "SDSW-Save-Editor.cia"
dst.parent.mkdir(exist_ok=True)
elf = ROOT / "SDSW-Save-Editor.elf"
if elf.is_file() and ("v" + ver).encode() not in elf.read_bytes() and ver.encode() not in elf.read_bytes():
    sys.exit("the built program does not contain version " + ver + ": rebuild it first (clean the build folder)")
shutil.copyfile(ROOT / "SDSW-Save-Editor.cia", dst)
data = dst.read_bytes()
(ROOT / "update" / "app.json").write_text(json.dumps({
    "schema": 1, "version": ver, "size": len(data), "sha256": hashlib.sha256(data).hexdigest(),
    "url": RAW + "update/SDSW-Save-Editor.cia", "notes": sys.argv[1] if len(sys.argv) > 1 else ""}, indent=2) + "\n", newline="\n")
print("published", ver, len(data), "bytes")
