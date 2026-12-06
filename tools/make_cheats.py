#!/usr/bin/env python3
"""Build a bounded offline index of constant GameShark codes from mupencheat.txt."""
import argparse
import hashlib
import re
from collections import defaultdict
from pathlib import Path

PIN = "f215da56a150683005813e6795ed473a4d45bf2f"
SHA = "d3206c3f5cf57a8ebcc29729837fb9f5c1645a6c571e68aa08a178db2e950b36"
GROUP = re.compile(r"crc ([0-9a-f]{8})-([0-9a-f]{8})-C:([0-9a-f]{2})", re.I)
CODE = re.compile(r"([0-9a-f]{8})[ \t]+([0-9a-f]{4})", re.I)

def convert(source):
    games = defaultdict(dict)
    key, label, rows = None, None, []
    def flush():
        if not (key and label and 1 <= len(rows) <= 32):
            return
        seen = {}
        for address, value in rows:
            width = 1 if address >> 24 == 0x80 else 2
            offset = address & 0xFFFFFF
            for i, b in enumerate(value.to_bytes(width, "big")):
                if seen.setdefault(offset+i, b) != b:
                    return
        data = "+".join(f"{address:08X} {value:04X}" for address, value in rows)
        # A conflicting duplicate within the exact same cartridge section
        # is ambiguous. Exclude it rather than selecting a favorite variant.
        if label in games[key] and games[key][label] != data:
            games[key][label] = None
        else:
            games[key][label] = data
    valid = True
    for raw in source.splitlines():
        line = raw.strip()
        if line.startswith(("crc ", "gn ", "cn ")):
            if valid:
                flush()
            label, rows, valid = None, [], True
            if line.startswith("crc "):
                match = GROUP.fullmatch(line)
                key = "".join(match.groups()).upper() if match else None
                if key and key[:16] == "0000000000000000":
                    key = None
            if line.startswith("cn "):
                label = " ".join(line[3:].replace("\\", " / ").split())[:100]
        elif not label or not line or line.startswith(("cd ", "//")):
            continue
        else:
            m = CODE.fullmatch(line)
            if not m or len(rows) >= 32:
                valid = False
                continue
            address, value = (int(s, 16) for s in m.groups())
            offset = address & 0xFFFFFF
            op = address >> 24
            if offset >= 0x400000 or op not in (0x80, 0x81) or (op == 0x80 and value > 0xFF) or (op == 0x81 and offset % 2):
                valid = False
                continue
            rows.append((address, value))
    if valid:
        flush()
    return [(key, name, codes) for key, entries in sorted(games.items())
            for name, codes in list(entries.items())[:256] if codes]

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("source", type=Path)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    raw = args.source.read_bytes()
    if hashlib.sha256(raw).hexdigest() != SHA:
        raise SystemExit("Unexpected upstream mupencheat.txt checksum")
    rows = convert(raw.decode("cp1252", errors="replace"))
    args.output.write_text("".join("\t".join(row) + "\n" for row in rows), encoding="utf-8")
    print(f"{len(rows)} supported cheats across {len({x[0] for x in rows})} cartridge identities")
