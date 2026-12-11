# v1.0.0-Stable verification

- **Native build: PASS.** Fresh AArch64 link and NRO packaging with devkitA64 GCC 15.2.0, libounce 20261127, OunceVK 20261123.1, libkaihen 20261201.1, and CMake 4.5.1. Built offline from the checksum-verified bundled source snapshots.
- **KaiHEN metadata: PASS.** Title `NS2xN64`, version `v1.0.0-Stable`, existing author `SwitchNest`, original icon. The offline catalog and entire RomFS match the previous GBX Menu build byte for byte.
- **Binary comparison: PASS.** The executable image matches the preserved GBX Menu preview except for two copies of the 20-byte build ID. The tile metadata changed as intended. No gameplay or save code changed.
- **NRO SHA-256:** `40f8eceb4246889dff692454722e9d4751277b0bb9a8dee5bf5a6f7b19355930`
- **Previous preview preserved:** frontend checkpoint `fc94139b53995dc4cdbbad7900f5852fd9865382`; preview NRO SHA-256 `4b2780f176c013fcda53e4848c752030675ac06fadaba88ce45a73819d33b537`.
- **Limitations:** The pinned upstream core emitted existing compile warnings (macro redefinition and discarded const qualifier). No physical Switch 2, real NAS, or pairing test was run for this kit.

## Automated results

```text
Audio: phase continuity, FIFO bounds, non-destructive retry, NTSC/PAL cadence and simulated one- and two-frame stalls passed
ROM byte orders, save identity, and SMB input guardrails PASS
Saved display modes, full-screen geometry, native text scale, and validated SMB config PASS
Core pace and bounded catch-up PASS (50 / 59.94 / 60 Hz)
SD copy validation, exact bytes, cancellation, and no overwrite PASS
Patch parser, touch-only search, double-B exit and sideways Joy-Con routing PASS
GLideN64 textured rectangles, safe uniform bounds, and JIT reserve/fallback/cleanup PASS
Offline catalog revision isolation, valid Mario Kart USA codes, and gameplay mapping passed
Ten state slots, isolation, checksums, failed-import protection and interrupted-overwrite recovery passed
PASS: real N64 pause drawing, 20 focus/guard cases, live settings blocked on state fault
```

Re-run from the project root after the bundled native build:

```sh
bash tools/test.sh build/mupen-bundled build/romfs/cheats.tsv
python3 tests/gbx_pause.py
python3 tests/release_metadata_test.py dist/NS2xN64.nro
(cd dist && sha256sum -c SHA256SUMS)
```

## Before publishing

Confirm the KaiHEN tile shows the intended title/version. On Switch 2, launch a known-good cartridge using the default core, open the in-game menu, check sound and pause/resume, then save and reload a spare slot and return to the library. Repeat one launch with the alternate core. If NAS or two-player support is part of the announcement, test one real NAS launch and one two-player session. This kit is prepared but not published.
