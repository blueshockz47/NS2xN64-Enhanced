# NS2xN64 v1.0.0-Stable

Nintendo 64 emulation for Nintendo Switch 2, with a Liquid Glass library and a refreshed in-game menu.

- Five internal render sizes on both cores, from 320×240 to 1440×1080. The lighter default is unchanged.
- Reduced presentation overhead on gameplay frames without overlays. Actual FPS improvements depend on the title and hardware.
- High-quality cubic upsampling for stereo audio, with Standard/Linear available under Settings → Audio.
- Four themes: Prism Violet, Glacier Blue, Emerald Glass and Amber Glass.

- Two selectable cores: ParaLLEl-N64 + Glide64 and Mupen64Plus-Next + GLideN64.
- SD and signed SMB2/3 browsing, NAS launch from RAM and no-overwrite Copy to SD.
- Ten save-state slots per cartridge and core, local multiplayer in supported games, and built-in offline cheats.
- Live Audio and FPS controls in the in-game menu. File locations and saves are unchanged from the previous kit.

**Install:** Merge the install ZIP’s `switch/` into the SD root. When upgrading, replace only `switch/NS2xN64/NS2xN64.nro`. Keep your saves and settings. Uncompressed `.z64`, `.v64`, and `.n64` files go in `roms/n64/`; no games are bundled.

**Controls:** Press **A** on a game for launch options and **L3 + R3** during play for the in-game menu. Press **Y** in the NAS tab for connection settings.

See `VERIFICATION.md` before publishing. The version label does not establish hardware acceptance or compatibility with every game.
