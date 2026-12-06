# NS2xN64 Enhanced

A Nintendo 64 frontend for **Nintendo Switch 2**, with the SwitchNest Liquid Glass library and a pinned Mupen64Plus-Next core. This is the **v0.1.5 Core Lab** build, not a stable release.

## Install

1. Extract the install ZIP to the SD card. The separate test app goes in `switch/NS2xN64/NS2xN64-CoreLab.nro`. Keep your regular NRO to switch back quickly.
2. Put legally obtained uncompressed `.z64`, `.v64`, or `.n64` cartridges in `roms/n64/`.
3. Launch through your compatible Switch 2 homebrew environment. **A** opens game options. Choose **A · Launch game** for SD or **X · Launch game** for NAS. Keep your saves and settings. The original, redistributable diagnostic cartridge in the kit can be used without a commercial game.

## NAS

Press **Y** in the library, then **R** for **NAS / SMB**. Enter the NAS IPv4 address, share, optional folder, username, password, and optional domain. Pick **Save NAS settings**. The system keyboard masks the password and the page never displays it. The app saves the details in `switch/NS2xN64/smb.conf` on your SD card; do not share that file. Use a dedicated read-only account on a trusted local network.

- Press **ZR** to open NAS and refresh automatically. Press **X** to retry, or **ZL** for the SD library.
- SMB2/3 is authenticated and signed; guest access and SMB1 are not supported. Use an IPv4 address, not a hostname.
- Select a NAS title with **A**. Press **X · Launch game** to load it into RAM without keeping an SD copy, or **Y · Copy to SD** to save it to `roms/n64/` for offline play. **B** goes back or cancels an active transfer. Copy refuses to overwrite an existing title. Use **ZL** in the library to find the offline copy.
- The NAS is not accessed during play. Cartridge saves remain on SD and share a save identity across sources and byte orders.

## Controls

| Switch 2 | N64 or frontend |
|---|---|
| A / B | N64 A / B |
| + | N64 Start |
| Left stick / D-pad | N64 stick / D-pad |
| Right stick | C buttons |
| L / R | N64 L / R |
| ZL or ZR | N64 Z |
| Y in library | Open Settings (R3 also works) |
| L + R + + in game | Open the game menu (− and L3 + R3 still work) |
| ZL / ZR in library | SD / NAS |
| L / R in library | Page through the library (hold to repeat) |
| − / + in library | Search / switch List and Grid |
| B twice in library | Exit |
| D-pad / A in game menu | Navigate / select |
| B in game menu | Resume |

## Default playback profile

The Prism 64 KaiHEN tile is bundled. Games keep 4:3 and present at 640×480, with GLideN64 at 1× native internal resolution, HLE RSP, and Auto JIT with a cached-interpreter fallback. Framebuffer emulation and upstream per-game fixes remain enabled. Extra antialiasing and high-resolution texture packs are off. Press **Y → Game display** to choose:
- **Original 4:3** (first-launch default): 640×480 game output, native scale.
- **Performance**: 320×240 game output with the original 4:3 aspect ratio, for games that struggle at higher resolutions.
- **Full Screen 2×**: 1280×960 game output at 2× native rendering. Stretches to fill the display without changing game logic.

The display setting applies on the next launch. Under **Y → Display → CPU engine**, **Auto JIT** uses the ARM64 recompiler only after the arena and range publication are accepted by the installed kaiHEN loader. **Safe interpreter** disables JIT on the next game launch. Pause with **−** to see which engine is active. No firmware or loader changes are made by this build.

The renderer now supplies the texture coordinates missing from some GLideN64 tiles, guards its shader uniform cache, and skips reading unfilled asynchronous color buffers on Switch 2. Mario Kart 64's detected cartridge header enables its upstream native-resolution 2D and texture-bounds fixes. It does not force a frame-rate patch or disable framebuffer effects. For a first hardware comparison, start at **Performance**, open the Mario Kart 64 main menu and character selection, then race for 30 seconds. Pause and note the CPU engine and emulation pace. Test the same scene with Safe interpreter only if you need to isolate JIT behavior.

 The game loop can run a second core step after a brief delay without adding a second on-screen draw. The pause menu reports **emulation pace**, not distinct game frames: a game that originally draws at 20 or 30 FPS can be at full speed. This build does not force any title to 60 FPS. Menu text uses device-pixel font rasterization and alignment. The defaults follow [Libretro's Mupen64Plus-Next documentation](https://docs.libretro.com/library/mupen64plus/) and were cross-checked against the pinned option implementation.

Core audio is 44.1 kHz stereo. The app preserves the core's PAL/NTSC rate and resamples to the console's reported rate (normally 48 kHz). Six 512-frame blocks are primed before playback (64 ms at 48 kHz); eight output slots cap the queued audio. The larger buffer is intended to absorb brief stalls, not to increase game speed. Simulated buffering and diagnostic playback passed computer tests; audible output and game speed still need Switch 2 hardware testing.

## Compare cores

Under **Y → Display → Emulator core**, choose **Mupen64Plus-Next + GLideN64** (default) or **ParaLLEl-N64 + Glide64 (Lab)**. Exit and relaunch the title after changing cores. The Lab renderer runs at 320×240 in 4:3; use the **Performance** preset with Mupen for comparable output size. Pause with **L + R + +** and compare the picture, audio and pace in the same scene. The Lab backend is experimental, not a proven speed upgrade.

The Lab core stores its own cartridge saves under `switch/NS2xN64/lab-saves/`. It does not import, replace or delete Mupen saves. Returning to the default core restores access to the existing `saves/` folder. System files are similarly separated. No Nintendo ROM is bundled.

## Test status

Native Ounce SDK Core Lab build passed. On Linux, ParaLLEl-N64 → Mupen64Plus-Next → ParaLLEl-N64 ran the original diagnostic in one session, producing color frames and stereo audio again after switching back. On Linux, the real core rendered **180 video frames and emitted 131,088 stereo audio frames per run**, across three consecutive open/close cycles for each of the three display modes using the original diagnostic ROM. ROM byte order, bounded audio buffering, and authenticated signed SMB2 listing/read and byte-exact SD copying passed computer tests. Try first with the diagnostic cartridge on SD and NAS, then play an owned game for a few minutes. The test cartridge shows color bars and emits a tone; use low volume.

The ARM64 JIT build links successfully; its console execution, rendering in commercial games, performance and audible playback are **not yet verified on Switch 2 hardware**. This build does not claim full speed or glitch-free audio across the library. One controller, cartridge saves, no save states, no commercial ROMs, and no BIOS downloads.

## Build and credits

Run `bash tools/build.sh` with devkitA64, the Ounce Switch 2 SDK, and their Switch/Switch 2 portlibs installed. `DEVKITPRO` defaults to `/opt/devkitpro`. The build output is `dist/NS2xN64.nro`; the install kit renames it `NS2xN64-CoreLab.nro`. Run `bash tools/test.sh` for ROM/SMB parser and audio unit tests. See [DEVELOPMENT.md](DEVELOPMENT.md) for diagnostic/SMB testing.

- [Mupen64Plus-Next](https://github.com/libretro/mupen64plus-libretro-nx), including GLideN64, for emulation and rendering.
- Selected rendering and ARM64 JIT changes adapted from [RetroArch for Switch 2 core patch](https://github.com/NerdsMcGee/retroarch-s2/blob/424b87a773a5e6122903302d84abe5f22fe03cd2/switch2/patches/libretro-mupen64plus_next.patch), with project-specific lifecycle checks.
- [ParaLLEl-N64](https://github.com/libretro/parallel-n64/tree/c994dee138110a7386e3539d94222c14730a2a50), including the lab Glide64 renderer.
- [libsmb2](https://github.com/sahlberg/libsmb2) for signed network reads.
- Open Sans is an unmodified font asset with its own license under `assets/fonts/`.
- NS2xN64 frontend is GPL-2.0-or-later; bundled components retain their original licenses. Not affiliated with Nintendo.
