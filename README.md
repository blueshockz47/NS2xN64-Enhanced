# NS2xN64 Enhanced

<p align="center">
  <img src="assets/icon.jpg" width="160" alt="NS2xN64 app icon" />
</p>

Nintendo 64 emulation for **Nintendo Switch 2**, with the SwitchNest Liquid Glass interface and a game library that works with SD cards and NAS shares.

**Current test build: v0.1.8 Preview.** [Preview source and setup guide](https://github.com/blueshockz47/NS2xN64-Enhanced/tree/feature/core-lab). The features below are available on that branch. The default branch keeps the earlier single-core build; this preview is not a stable release.

## Features

| Area | What’s included in v0.1.8 |
|---|---|
| **Emulation** | **ParaLLEl-N64 + Glide64** by default, with **Mupen64Plus-Next + GLideN64** selectable. Auto JIT falls back to the interpreter when unavailable; Safe interpreter is also selectable. |
| **Video & audio** | ParaLLEl renders at **1× (320×240)** or **2× (640×480)** with a separate fullscreen toggle. Mupen offers Performance, Original and Full Screen 2× presets. Optional FPS counter, stereo audio and mute. |
| **Library** | List and grid views, SD-only All Games, Favourites, Recent, and a dedicated NAS tab. Search with the touchscreen or **−**. Hold **L/R** to page quickly. Press **B** twice to exit. |
| **Interface** | NS2xPCSX-style button placement, a controller badge that follows your input, and optional moving XMB-style waves. General Settings is grouped into Emulation, Game Display and Interface. |
| **NAS / SMB** | Signed SMB2/3 with in-app setup and auto-refresh on entering the NAS tab. Launch into RAM without keeping an SD copy, or copy to SD without overwriting an existing file. |
| **Controllers** | Local multiplayer in supported games with two sideways Joy-Con. Remap N64 A, B, Z, L, R and Start under **Settings → Controllers**. |
| **Saves** | Regular cartridge saves and **10 save-state slots per game and core**. Loads and overwrites require confirmation; loading a state preserves current cartridge-save memory. |
| **Offline cheats** | **6,256 supported entries across 528 ROM versions**, plus custom GameShark patch files. Cheats start off; an enabled cheat or patch pauses saving and disables save states for that session. |

## Getting started

1. Place `NS2xN64.nro` in `switch/NS2xN64/` on the SD card. When updating, replace only the NRO and keep your saves and settings.
2. Put your own uncompressed `.z64`, `.v64`, or `.n64` files in `roms/n64/`. No commercial games are included.
3. Launch through your compatible Switch 2 homebrew environment. Press **A** on a game for launch options or **A → L** for offline cheats.
4. In a game, click **L3 + R3** to open the pause menu. Select **Save / Load State**; **X** saves and **Y** loads. The same shortcut is shown briefly when a game starts.

For NAS setup, open the **NAS** tab and press **Y**. Use an IPv4 address and a dedicated, read-only SMB account. [See the full controls and NAS guide](https://github.com/blueshockz47/NS2xN64-Enhanced/blob/feature/core-lab/README.md).

## Test status

Native Switch 2 compilation and computer tests passed. Both cores saved and loaded states after restarting on the host. Compatibility, audio, and two-player pairing in this exact build still need physical Switch 2 testing.

## License and credits

The NS2xN64 frontend is licensed under [GPL-2.0-or-later](LICENSE). Third-party components retain their own licenses. Thanks to the teams behind ParaLLEl-N64, Mupen64Plus-Next, GLideN64, and libsmb2; to Gent for the [GPL-licensed cheats catalog](https://github.com/mupen64plus/mupen64plus-core/blob/f215da56a150683005813e6795ed473a4d45bf2f/data/mupencheat.txt); and to the contributors credited in the [preview documentation](https://github.com/blueshockz47/NS2xN64-Enhanced/blob/feature/core-lab/README.md#build-and-credits). Not affiliated with Nintendo.

## Support

[![Buy me a coffee on Ko-fi](https://img.shields.io/badge/Ko--fi-Buy%20me%20a%20coffee-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/blueshockz47)

Support is optional. Thanks for trying NS2xN64!
