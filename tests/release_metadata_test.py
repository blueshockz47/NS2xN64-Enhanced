#!/usr/bin/env python3
"""Check the exact KaiHEN tile title, version, icon and asset layout."""
import struct
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
nro = Path(sys.argv[1]).read_bytes()
assert nro[16:20] == b"NRO0"
asset = struct.unpack_from("<I", nro, 24)[0]
assert nro[asset:asset + 4] == b"ASET"
sections = []
for slot in range(3):
    off, size = struct.unpack_from("<QQ", nro, asset + 8 + 16 * slot)
    assert off >= 56 and size and asset + off + size <= len(nro)
    sections.append(nro[asset + off:asset + off + size])
icon, nacp, romfs = sections
assert icon == (root / "assets/icon.jpg").read_bytes()
assert len(nacp) == 0x4000
assert nacp[:0x200].split(b"\0", 1)[0] == b"NS2xN64"
assert nacp[0x200:0x300].split(b"\0", 1)[0] == b"SwitchNest"
version = (root / "VERSION").read_text().strip()
assert nacp[0x3060:0x3070].split(b"\0", 1)[0] == version.encode("ascii")
assert b"cheats.tsv" in romfs
print(f"PASS: NRO/ASET bounds, original icon, SwitchNest author, {version} title metadata and offline catalog")
