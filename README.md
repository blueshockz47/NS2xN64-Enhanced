<p align="center">
  <img src="assets/icon.jpg" width="160" alt="NS2xN64 app icon">
</p>

<h1 align="center">NS2xN64-Enhanced</h1>

<p align="center">
  Nintendo 64 homebrew emulator for Nintendo Switch 2.<br>
  Two selectable cores. Liquid Glass interface. SD and NAS game access.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Nintendo%20Switch%202-blue?style=flat-square" alt="Nintendo Switch 2">
  <img src="https://img.shields.io/badge/Version-v1.0.0--Stable-brightgreen?style=flat-square" alt="v1.0.0-Stable">
  <img src="https://img.shields.io/badge/Cores-2-blueviolet?style=flat-square" alt="Two emulator cores">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-GPL--2.0--or--later-green?style=flat-square" alt="GPL-2.0-or-later"></a>
</p>

<p align="center">
  <a href="https://github.com/blueshockz47/NS2xN64-Enhanced/releases/tag/v1.0.0-Stable"><strong>Download v1.0.0-Stable</strong></a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#installation">Installation</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

## Overview

NS2xN64-Enhanced combines two Nintendo 64 emulator cores in one native Switch 2 homebrew app, featuring a GBX-style Liquid Glass game library, configurable graphics and audio, offline cheats, save states and local network storage support.

## Screenshots

A look at the Liquid Glass interface, offline cheat manager and configurable settings. Select any screenshot to view it at full size.

| Game library | Offline cheat manager |
| :---: | :---: |
| [![Favourites and game library tabs](2026121111175500-F7C842DDF96D6F312ACF26CAB70CC718L.jpg)](2026121111175500-F7C842DDF96D6F312ACF26CAB70CC718L.jpg) | [![Offline cheat selection menu](2026121111181500-F7C842DDF96D6F312ACF26CAB70CC718L.jpg)](2026121111181500-F7C842DDF96D6F312ACF26CAB70CC718L.jpg) |
| **General settings** | **Controller settings** |
| [![Emulator core, rendering and FPS settings](2026121111183800-F7C842DDF96D6F312ACF26CAB70CC718L.jpg)](2026121111183800-F7C842DDF96D6F312ACF26CAB70CC718L.jpg) | [![Joy-Con pairing and button mapping](2026121111184900-F7C842DDF96D6F312ACF26CAB70CC718L.jpg)](2026121111184900-F7C842DDF96D6F312ACF26CAB70CC718L.jpg) |

## Features

| Feature | Description |
| --- | --- |
| Dual emulator cores | ParaLLEl-N64 + Glide64 (default), or Mupen64Plus-Next + GLideN64. |
| Liquid Glass interface | GBX-style library and pause menu, four themes, animated XMB background, list and grid views. |
| Game library | All Games, Favourites, Recent and NAS tabs, with search. |
| Graphics | Five internal render sizes per core up to 1440×1080, aspect-fit or fullscreen display. |
| CPU and performance | Auto ARM64 JIT where supported, safe interpreter fallback, optional FPS counter. |
| Audio | Stereo output, cubic or linear resampling, regional timing and live mute controls. |
| Save states | Ten slots per cartridge and core, with integrity checks and recovery. |
| Offline cheats | 6,256 supported entries across 528 ROM identities; no internet required. |
| Controllers | Configurable button mapping and two-player sideways Joy-Con support for compatible games. |
| NAS | Authenticated, signed SMB2/3; load games into RAM or copy to SD for offline play. |

## Download

**Latest stable release — December 11, 2026**

| File | Description |
| --- | --- |
| [NS2xN64-v1.0.0-Stable-Install.zip](https://github.com/blueshockz47/NS2xN64-Enhanced/releases/download/v1.0.0-Stable/NS2xN64-v1.0.0-Stable-Install.zip) | Ready-to-install Switch 2 package |
| [NS2xN64-v1.0.0-Stable-Source.zip](https://github.com/blueshockz47/NS2xN64-Enhanced/releases/download/v1.0.0-Stable/NS2xN64-v1.0.0-Stable-Source.zip) | Matching source and build materials |
| [SHA256SUMS.txt](https://github.com/blueshockz47/NS2xN64-Enhanced/releases/download/v1.0.0-Stable/SHA256SUMS.txt) | Download integrity checks |

[View the full release](https://github.com/blueshockz47/NS2xN64-Enhanced/releases/tag/v1.0.0-Stable) · [What's new](CHANGELOG.md)

## Installation

### Requirements

- Nintendo Switch 2 with a working KaiHEN-compatible homebrew environment.
- microSD card with sufficient free space.
- Your own legally obtained, uncompressed Nintendo 64 game files (`.z64`, `.v64`, `.n64`).
- Optional: a trusted SMB2/3 NAS share.

### Install v1.0.0-Stable

1. Download the [v1.0.0-Stable install ZIP](https://github.com/blueshockz47/NS2xN64-Enhanced/releases/download/v1.0.0-Stable/NS2xN64-v1.0.0-Stable-Install.zip).
2. Back up your existing SD app folder, saves and settings.
3. Extract the install ZIP and merge its `switch/` folder into the root of your microSD card. Replace only the matching application NRO; retain user files.
4. Place your N64 games in `/roms/n64/` at the root of your microSD card (outside the app folder).
5. Launch **NS2xN64** through KaiHEN.
6. Select a game with **A**, then choose **A · Launch game** for SD or **X · Launch game** for NAS.

Archive obsolete preview NROs away from the SD card to avoid duplicate app tiles.

```text
SD card root/
├── roms/
│   └── n64/
└── switch/
    └── NS2xN64/
        ├── NS2xN64.nro
        ├── saves/
        ├── lab-saves/
        ├── states/
        └── patches/
```

User-data folders are shown for reference; they need not all be included in the install ZIP. No commercial game files are supplied.

## Quick controls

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

## NAS setup (optional)

Open **NAS → Y Settings** (or **Y → L** from the SD library). Enter the NAS IPv4 address, share, optional folder, username, password, and optional domain. Pick **Save NAS settings**. The system keyboard masks the password and the page never displays it. The app saves the details in `switch/NS2xN64/smb.conf` on your SD card; do not share that file. Use a dedicated read-only account on a trusted local network.

- Use **ZL/ZR** to switch tabs; NAS refreshes on entry. Press **X** to retry. From All Games, **ZL** jumps directly to NAS.
- SMB2/3 is authenticated and signed; guest access and SMB1 are not supported. Use an IPv4 address, not a hostname.
- Select a NAS title with **A**. Press **X · Launch game** to load it into RAM without keeping an SD copy, or **Y · Copy to SD** to save it to `roms/n64/` for offline play. **B** goes back or cancels an active transfer. Copy refuses to overwrite an existing title. Return to **All Games** to find the offline copy.
- The NAS is not accessed during play. Cartridge saves remain on SD and share a save identity across sources and byte orders.

## Settings

- **General → Render resolution:** Both cores support **320×240, 640×480, 960×720, 1280×960 and 1440×1080** internal targets. This does not change the console's output resolution. ParaLLEl defaults to 320×240, Mupen to 640×480. Normal presets retain 4:3; ParaLLEl has a separate Fullscreen toggle, and Mupen keeps its legacy stretched 1280×960 preset. Changes apply at the next launch. Drop to 640×480 or 320×240 if a title slows down. If an allocation fails the app retries at the core's default.
- **General → Emulation:** Auto JIT checks availability using the installed loader's supported API; Safe interpreter stays available. Pause to see the active CPU mode and emulation pace. No loader or firmware changes are performed.
- **General → Interface / FPS counter:** Off by default. When on, it reports how many game video frames the core submits per second. It does not force the game to run at 60 FPS.
- **General → Interface / Moving XMB waves:** On by default; turn motion off in Display for a static background.
- **General → Glass theme:** Prism Violet (original), Glacier Blue, Emerald Glass and Amber Glass. The theme applies immediately to the library and in-game overlays, not to gameplay colors.
- **Audio → Audio resampler:** High uses bounded cubic interpolation for upsampling and is the default. Standard restores the previous linear behavior. Equal-rate PCM is passed through unchanged. Stereo, regional tempo and queue size are unchanged.
- **Controllers:** Use **Button mapping** to reassign N64 A, B, Z, L, R and Start, or press **X** there to restore defaults. The layout applies to both players without changing library buttons. Choose **Pair Two Joy-Con** and press **SL + SR** on each sideways Joy-Con. Only games with built-in local multiplayer use the second controller. The app maps each analog stick independently. On a single Joy-Con, hold **SL + SR** and click the stick to pause. To use the C buttons, hold the stick click and use the face buttons.

ParaLLEl uses the existing `switch/NS2xN64/lab-saves/` slot. Mupen continues to use `saves/`. Choosing a core never migrates or deletes the other core's saves.

## Save states

1. In a game, click **L3 + R3**, select **Save / Load State** and choose one of ten slots with the D-pad. A sideways Joy-Con opens the game menu with **SL + SR + stick click**.
2. **X** saves to the highlighted slot. Press **X** again to replace an occupied slot; **B** cancels. **Y**, then **Y** again, loads a saved slot. **B** returns to the pause menu.
3. States are separate from regular cartridge saves and live under `switch/NS2xN64/states/`. Each exact cartridge and core has its own slots, shared between SD and NAS. Loading a state restores gameplay but preserves current cartridge-save memory. Keep using the game's own save system for long-term saves.

States are off during cheat/patch sessions. Saved data is checked for its ROM, core, size and integrity before loading. A verified replacement keeps the last version of that slot as a recovery copy; the app offers it when the current file is missing. States from other emulators and manual state-file imports are unsupported.

## Offline cheats and custom patches

In a game's options popup, choose **L · Offline cheats**. The built-in catalog contains **6,256 supported entries across 528 ROM identities**, matched to both header checksums and region. No internet is needed. **A** enables one selected code, **X** launches and **B** goes back. Cheats default off every launch. The catalog is derived from [Gent's GPL-licensed Mupen64Plus database](https://github.com/mupen64plus/mupen64plus-core/blob/f215da56a150683005813e6795ed473a4d45bf2f/data/mupencheat.txt); variable codes and unsupported types are filtered out.

For a separate custom patch, use **(+) Patch** in the game's options. A modified session can read existing cartridge saves but cannot write them. A mismatched ROM ID blocks a patched launch.

Place `<exact cartridge filename>.patch` in `switch/NS2xN64/patches/` (also works with the same filename on NAS). The first line is the ROM ID, generated with `python3 tools/patch_id.py <rom path>`. Below it, put one GameShark code per line, in `AAAAAAAA VVVV` format. Only constant writes of type **80** (byte) and **81** (aligned halfword) to base N64 RDRAM are accepted, up to 32 entries. No conditional or other code types are supported. For development, generate an original diagnostic cartridge with `python3 tests/make_cart.py build/diagnostic.z64` after creating the build directory.

## What's new in v1.0.0-Stable

- Five internal rendering resolutions for both cores, up to 1440×1080, with safe allocation fallback.
- Reduced redundant graphics setup during gameplay and paused overlays.
- High-quality cubic audio resampling, with a Standard/Linear option.
- Four glass themes: Prism Violet, Glacier Blue, Emerald Glass and Amber Glass.
- Existing save paths, state format and lower-resolution defaults preserved.

## Version and verification

**v1.0.0-Stable — published December 11, 2026.**

The refreshed kit preserves the core pins, default resolution and save paths. Its gameplay presentation skips UI-only work when there is no overlay, without changing the emulated game rate. Native AArch64 compilation, NRO packaging, KaiHEN title/version checks and automated regression tests passed.

The repository verification record still calls for a final physical-console smoke test of this release kit, including real NAS and two-player checks if those features are announced. Game compatibility and performance vary; a universal 60 FPS guarantee is not claimed.

- [Release changelog](CHANGELOG.md)
- [Verification results and hardware checklist](VERIFICATION.md)
- [Development guide](DEVELOPMENT.md)

NRO SHA-256:

`19795d83a0fcf9be8b5c892407e107f3cb60bdc38abda31c268c341569e5a0b4`

## Build from source and credits

Run `bash tools/build.sh` with devkitA64, the Ounce Switch 2 SDK, and their Switch/Switch 2 portlibs installed. `DEVKITPRO` defaults to `/opt/devkitpro`. The build output is `dist/NS2xN64.nro`; use `NS64_BUNDLED_SOURCES=1` to build from the checksum-verified archives included in the source kit without Git fetches. Run `bash tools/test.sh` for ROM/SMB parser and audio unit tests. See [DEVELOPMENT.md](DEVELOPMENT.md) for diagnostic/SMB testing.

- [Mupen64Plus-Next](https://github.com/libretro/mupen64plus-libretro-nx), including GLideN64, for emulation and rendering.
- Selected rendering and ARM64 JIT changes adapted from [RetroArch for Switch 2 core patch](https://github.com/NerdsMcGee/retroarch-s2/blob/424b87a773a5e6122903302d84abe5f22fe03cd2/switch2/patches/libretro-mupen64plus_next.patch), with project-specific lifecycle checks.
- [ParaLLEl-N64](https://github.com/libretro/parallel-n64/tree/c994dee138110a7386e3539d94222c14730a2a50), including the Glide64 renderer.
- [libsmb2](https://github.com/sahlberg/libsmb2) for signed network reads.
- Open Sans is an unmodified font asset with its own license under `assets/fonts/`.
- Open-source contributions from the upstream projects and Switch 2 homebrew community.

Maintained by **blueshockz47 / SwitchNest**. This is an independent homebrew project and is not affiliated with Nintendo.

## License

The NS2xN64 frontend is licensed under **GPL-2.0-or-later**. See the [GNU General Public License](LICENSE). Bundled cores, libraries, cheat data and font assets retain their respective licenses and notices. Consult the corresponding source kit and build instructions.

## Support the project

If you enjoy NS2xN64-Enhanced and would like to support continued development:

[![Buy me a coffee on Ko-fi](https://img.shields.io/badge/Ko--fi-Buy%20me%20a%20coffee-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/blueshockz47)

Support is optional. Thank you for trying NS2xN64!
