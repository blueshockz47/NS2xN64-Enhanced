# NS2xN64 Enhanced

A Nintendo 64 frontend for **Nintendo Switch 2**. This is the private **v0.1.8 Preview**, not a stable release. The library uses the NS2xPCSX button layout with N64 colors, moving XMB-style waves, and a controller badge whose stick follows the joystick or D-pad.

## Install

1. Back up the SD app folder. Extract the test kit to the SD card, or replace only `switch/NS2xN64/NS2xN64.nro`. Keep your saves and settings. The old Core Lab NRO can coexist as a fallback.
2. Put legally obtained uncompressed `.z64`, `.v64`, or `.n64` cartridges in `roms/n64/`.
3. Launch through your compatible Switch 2 homebrew environment. **A** opens game options. Choose **A · Launch game** for SD or **X · Launch game** for NAS. The original, redistributable diagnostic cartridge in the kit can be used without a commercial game.

## NAS

Open **NAS → Y Settings** (or **Y → L** from the SD library). Enter the NAS IPv4 address, share, optional folder, username, password, and optional domain. Pick **Save NAS settings**. The system keyboard masks the password and the page never displays it. The app saves the details in `switch/NS2xN64/smb.conf` on your SD card; do not share that file. Use a dedicated read-only account on a trusted local network.

- Use **ZL/ZR** to switch tabs; NAS refreshes on entry. Press **X** to retry. From All Games, **ZL** jumps directly to NAS.
- SMB2/3 is authenticated and signed; guest access and SMB1 are not supported. Use an IPv4 address, not a hostname.
- Select a NAS title with **A**. Press **X · Launch game** to load it into RAM without keeping an SD copy, or **Y · Copy to SD** to save it to `roms/n64/` for offline play. **B** goes back or cancels an active transfer. Copy refuses to overwrite an existing title. Return to **All Games** to find the offline copy.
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
| Y in library | Open Settings |
| RS click in library | Toggle Favourite for the selected SD game |
| L3 + R3 in game | Click both sticks to open the game menu (− also works) |
| ZL / ZR in library | Cycle All Games (SD), Favourites, Recent, NAS |
| L / R in library | Page through the library (hold to repeat) |
| − / + in library | Search (also tap search bar) / switch List and Grid |
| B twice in library | Exit |
| D-pad / A in game menu | Navigate / select |
| B in game menu | Resume |

## Settings

- **General → Game Display:** **ParaLLEl-N64 + Glide64** defaults to **1× (320×240), 4:3**. Choose **Render resolution → 2×** for a real 640×480 render target. **Fullscreen** is separate and stretches either resolution to fill the screen. An existing explicit core preference is kept. **Mupen64Plus-Next + GLideN64** remains selectable and supports Performance (320×240), Original (640×480), and Full Screen 2× (1280×960). Changes take effect at the next launch.
- **General → Emulation:** Auto JIT checks availability using the installed loader's supported API; Safe interpreter stays available. Pause to see the active CPU mode and emulation pace. No loader or firmware changes are performed.
- **General → Interface / FPS counter:** Off by default. When on, it reports how many game video frames the core submits per second. It does not force the game to run at 60 FPS.
- **General → Interface / Moving XMB waves:** On by default; turn motion off in General for a static background.
- **Audio:** Stereo is on by default and can be muted. Regional tempo is preserved. The front end resamples to the console's reported rate (normally 48 kHz) and primes six 512-frame blocks.
- **Controllers:** Use **Button mapping** to reassign N64 A, B, Z, L, R and Start, or press **X** there to restore defaults. The layout applies to both players without changing library buttons. Choose **Pair Two Joy-Con** and press **SL + SR** on each sideways Joy-Con. Only games with built-in local multiplayer use the second controller. The app maps each analog stick independently. On a single Joy-Con, hold **SL + SR** and click the stick to pause. To use the C buttons, hold the stick click and use the face buttons.

ParaLLEl uses the existing `switch/NS2xN64/lab-saves/` slot. Mupen continues to use `saves/`. Choosing a core never migrates or deletes the other core's saves.

## Save states

1. In a game, click **L3 + R3**, select **Save / Load State** and choose one of ten slots with the D-pad. A sideways Joy-Con opens the game menu with **SL + SR + stick click**.
2. **X** saves to the highlighted slot. Press **X** again to replace an occupied slot; **B** cancels. **Y**, then **Y** again, loads a saved slot. **B** returns to the pause menu.
3. States are separate from regular cartridge saves and live under `switch/NS2xN64/states/`. Each exact cartridge and core has its own slots, shared between SD and NAS. Loading a state restores gameplay but preserves current cartridge-save memory. Keep using the game's own save system for long-term saves.

States are off during cheat/patch sessions. Saved data is checked for its ROM, core, size and integrity before loading. A verified replacement keeps the last version of that slot as a recovery copy; the app offers it when the current file is missing. States from other emulators and manual state-file imports are unsupported.

## Offline patches

In a game's options popup, choose **L · Offline cheats**. The built-in catalog contains **6,256 supported entries across 528 ROM identities**, matched to both header checksums and region. No internet is needed. **A** enables one selected code, **X** launches and **B** goes back. Cheats default off every launch. The catalog is derived from [Gent's GPL-licensed Mupen64Plus database](https://github.com/mupen64plus/mupen64plus-core/blob/f215da56a150683005813e6795ed473a4d45bf2f/data/mupencheat.txt); variable codes and unsupported types are filtered out.

For a separate custom patch, use **(+) Patch** in the game's options. A modified session can read existing cartridge saves but cannot write them. A mismatched ROM ID blocks a patched launch.

Place `<exact cartridge filename>.patch` in `switch/NS2xN64/patches/` (also works with the same filename on NAS). The first line is the ROM ID, generated with `python3 tools/patch_id.py <rom path>`. Below it, put one GameShark code per line, in `AAAAAAAA VVVV` format. Only constant writes of type **80** (byte) and **81** (aligned halfword) to base N64 RDRAM are accepted, up to 32 entries. No conditional or other code types are supported. The kit includes a diagnostic patch to demonstrate the format; it targets the included original diagnostic, not a commercial game.

## Verification

Native Switch 2 compilation and computer tests passed before delivery. Both cores wrote and restored real save states in slots 1 and 10; unit tests exercised all ten slots, cross-core refusal, corruption and interrupted-overwrite recovery. The host harness exercises both cores using an original diagnostic cartridge, checks patch application and absence of leakage on the next launch, and verifies that patched sessions do not write saves. Host diagnostics confirm the four ParaLLEl resolution/aspect combinations. Host framebuffer previews also cover Settings, the built-in catalog and remapping. The new build's physical pairing, title compatibility, FPS and audio must still be checked on Switch 2 hardware. ParaLLEl was selected based on the owner's successful render test of the preceding Core Lab build.

## Build and credits

Run `bash tools/build.sh` with devkitA64, the Ounce Switch 2 SDK, and their Switch/Switch 2 portlibs installed. `DEVKITPRO` defaults to `/opt/devkitpro`. The build output is `dist/NS2xN64.nro`; use `NS64_BUNDLED_SOURCES=1` to build from the checksum-verified archives included in the source kit without Git fetches. Run `bash tools/test.sh` for ROM/SMB parser and audio unit tests. See [DEVELOPMENT.md](DEVELOPMENT.md) for diagnostic/SMB testing.

- [Mupen64Plus-Next](https://github.com/libretro/mupen64plus-libretro-nx), including GLideN64, for emulation and rendering.
- Selected rendering and ARM64 JIT changes adapted from [RetroArch for Switch 2 core patch](https://github.com/NerdsMcGee/retroarch-s2/blob/424b87a773a5e6122903302d84abe5f22fe03cd2/switch2/patches/libretro-mupen64plus_next.patch), with project-specific lifecycle checks.
- [ParaLLEl-N64](https://github.com/libretro/parallel-n64/tree/c994dee138110a7386e3539d94222c14730a2a50), including the Glide64 renderer.
- [libsmb2](https://github.com/sahlberg/libsmb2) for signed network reads.
- Open Sans is an unmodified font asset with its own license under `assets/fonts/`.
## License

The NS2xN64 frontend is licensed under [GPL-2.0-or-later](LICENSE). Bundled dependencies and assets retain their own licenses. Not affiliated with Nintendo.

## Support

[![Buy me a coffee on Ko-fi](https://img.shields.io/badge/Ko--fi-Buy%20me%20a%20coffee-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/blueshockz47)

Support is optional. Thanks for trying NS2xN64!
