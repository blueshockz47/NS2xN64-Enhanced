#!/usr/bin/env python3
"""Print the canonical ROM ID used by an NS2xN64 offline patch."""
import sys
from pathlib import Path
if len(sys.argv) != 2:
    raise SystemExit("Usage: python3 tools/patch_id.py /path/to/game.z64")
p = Path(sys.argv[1])
size = p.stat().st_size
if not 4096 <= size <= 64 * 1024 * 1024 or size % 4:
    raise SystemExit("Not a supported N64 cartridge size")
data = bytearray(p.read_bytes())
header = bytes(data[:4])
if header == bytes.fromhex("37804012"):
    data[::2], data[1::2] = data[1::2], data[::2]
elif header == bytes.fromhex("40123780"):
    data[0::4], data[1::4], data[2::4], data[3::4] = data[3::4], data[2::4], data[1::4], data[0::4]
elif header != bytes.fromhex("80371240"):
    raise SystemExit("Not a supported N64 cartridge header")
h = 14695981039346656037
for b in data:
    h = ((h ^ b) * 1099511628211) & ((1 << 64) - 1)
print(f"id={h:016x}")
