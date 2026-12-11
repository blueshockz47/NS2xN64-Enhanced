# v1.0.0-Stable refresh verification

- **Native build and packaging:** PASS. Fresh AArch64 link with devkitA64 GCC 15.2.0, libounce 20261127, OunceVK 20261123.1 and libkaihen 20261201.1, from the pinned bundled sources. The NRO keeps its original icon, SwitchNest author, RomFS contents, and `v1.0.0-Stable` display version.
- **Both host cores:** PASS. The original diagnostic cartridge launched three times at each added target (960×720, 1280×960 and 1440×1080), for 18 launches. Each run produced 180 video callbacks and audio. These host cores used software OpenGL ES on Linux; the test does not verify physical-console FPS or switch-specific JIT.
- **Renderer:** PASS. Real OpenGL ES framebuffer allocation, five resolutions in fit and fullscreen, gameplay presentation pixel parity, and four distinct colors rendered for both background and panels.
- **Audio:** PASS. Chunking invariance, native-rate bit-exactness, legacy standard mode, PAL/NTSC timing and bounded sample tests. ASan/UBSan audio regression passed. With synthetic 44.1→48 kHz tones, cubic produced 17.9%, 36.4% and 25.2% of the linear algorithm's RMS error at 1, 4 and 8 kHz, respectively. No console speaker or underrun measurements were performed.
- **Save safety:** PASS. Both real host cores wrote and restored slots 1 and 10, preserved cartridge RAM, rejected corruption, and reopened a saved slot after core shutdown. Existing paths and slot metadata are unchanged.
- **Previous kit retained:** prior source `28fef2203a3687d8eb512a6e96e19d9827edf621`; prior NRO SHA-256 `40f8eceb4246889dff692454722e9d4751277b0bb9a8dee5bf5a6f7b19355930`.
- **Refreshed NRO SHA-256:** `19795d83a0fcf9be8b5c892407e107f3cb60bdc38abda31c268c341569e5a0b4`.

## Host regression output

```text
Cubic vs linear at 1000 Hz: 17.9% of linear RMS error
Cubic vs linear at 4000 Hz: 36.4% of linear RMS error
Cubic vs linear at 8000 Hz: 25.2% of linear RMS error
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
PASS: real GLES framebuffer bounds, fit/full render parity on gameplay fast path, and four distinct rendered themes

Diagnostic cartridge: both real host cores, Render / Audio
Mupen64Plus-Next cycle 1: 960x720, 180 frames, 131088 audio samples
Mupen64Plus-Next cycle 2: 960x720, 180 frames, 131088 audio samples
Mupen64Plus-Next cycle 3: 960x720, 180 frames, 131088 audio samples
Mupen64Plus-Next cycle 1: 1280x960, 180 frames, 131088 audio samples
Mupen64Plus-Next cycle 2: 1280x960, 180 frames, 131088 audio samples
Mupen64Plus-Next cycle 3: 1280x960, 180 frames, 131088 audio samples
Mupen64Plus-Next cycle 1: 1440x1080, 180 frames, 131088 audio samples
Mupen64Plus-Next cycle 2: 1440x1080, 180 frames, 131088 audio samples
Mupen64Plus-Next cycle 3: 1440x1080, 180 frames, 131088 audio samples
ParaLLEl-N64 cycle 1: 960x720, 180 frames, 132978 audio samples
ParaLLEl-N64 cycle 2: 960x720, 180 frames, 132978 audio samples
ParaLLEl-N64 cycle 3: 960x720, 180 frames, 132978 audio samples
ParaLLEl-N64 cycle 1: 1280x960, 180 frames, 132978 audio samples
ParaLLEl-N64 cycle 2: 1280x960, 180 frames, 132978 audio samples
ParaLLEl-N64 cycle 3: 1280x960, 180 frames, 132978 audio samples
ParaLLEl-N64 cycle 1: 1440x1080, 180 frames, 132978 audio samples
ParaLLEl-N64 cycle 2: 1440x1080, 180 frames, 132978 audio samples
ParaLLEl-N64 cycle 3: 1440x1080, 180 frames, 132978 audio samples

Save-state restart diagnostics
ParaLLEl-N64: slots 1 and 10 restored RDRAM, preserved cartridge RAM, and rejected corruption.
Mupen64Plus-Next: slots 1 and 10 restored RDRAM, preserved cartridge RAM, and rejected corruption.
ParaLLEl-N64: saved slot reopened after complete core shutdown and restart.
Mupen64Plus-Next: saved slot reopened after complete core shutdown and restart.
```

## Switch 2 publication check

1. Confirm the KaiHEN tile and run a known-good cartridge at the existing default resolution.
2. On each core, try 1440×1080, then return to the default. Check whether frame pacing and audio stay steady; try 960×720 as a lower-cost quality setting.
3. Switch between High/Cubic and Standard/Linear in Library Settings → Audio, relaunch the same game, and compare. Open the pause menu and try a spare save slot.
4. Cycle the themes. Exit to the library, then close and reopen to check preference persistence. Check real NAS and two-player pairing if announcing them.

No physical-console performance/compatibility results or public release are implied by this record.
