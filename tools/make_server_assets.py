#!/usr/bin/env python3
"""Make the match server's asset folder from your own copy of the game.

usage: make_server_assets.py EXTRACTED_DISC_ASSETS OUT_DIR
Music is left out (the server is silent); models are converted like the disc patcher does.
"""
import sys, pathlib, shutil
here = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(here))
import dcm_convert
src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
n = 0
for f in sorted(src.rglob("*")):
    if not f.is_file(): continue
    rel = f.relative_to(src)
    if rel.parts[:2] == ("audio", "music") or rel.suffix.lower() in (".raw", ".ogg"): continue
    dst = out / rel
    dst.parent.mkdir(parents=True, exist_ok=True)
    raw = f.read_bytes()
    if f.suffix.lower() == ".dcm" and dcm_convert.is_v0(raw):
        raw = dcm_convert.convert(raw); n += 1
    dst.write_bytes(raw)
shutil.copytree(here.parent / "disc/assets/dc99", out / "dc99", dirs_exist_ok=True)
print(n, "models converted;", sum(f.stat().st_size for f in out.rglob("*") if f.is_file()) // 2**20, "MB")
