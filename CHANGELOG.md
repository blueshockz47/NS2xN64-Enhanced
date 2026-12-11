# Changelog

## v1.0.0-Stable (render, audio and theme refresh)

- Added 960×720 and 1440×1080 internal rendering to both cores, plus 1280×960 in 4:3, with existing lower presets and a safe allocation fallback.
- Reduced graphics state setup on plain gameplay frames and repeated paused-overlay swaps. No frame skip, speed changes or claims of higher physical FPS.
- Added a cubic upsampler for smoother stereo playback and a Standard/Linear fallback.
- Added Glacier Blue, Emerald Glass and Amber Glass alongside the original Prism Violet.
- Kept the default resolution, SD path and existing save/state format. Existing lower-resolution preferences retain their meaning.

## v1.0.0-Stable (original kit)

- Finalize the NS2xN64 KaiHEN title and version; keep the existing icon and author.
- Package for the canonical `/switch/NS2xN64/` install folder without shipping or migrating saves, settings or NAS credentials.
- Retain the GBX-style library and pause menu, live Audio/FPS controls, two selectable cores, ten per-cartridge/core state slots, offline cheats and signed SMB2/3.
- No changes to emulation, ROM compatibility policy or gameplay performance settings in this release cleanup.

## v1.0.1-ART1 (hardware-test preview)

- Load covers for SD and SMB libraries from local PNGs, a LAN HTTP export, or signed SMB. Match exact filenames and preserve nested paths.
- Add a persistent, size-limited microSD cache and placeholder artwork. Fetch and decode off the UI thread; limit GPU texture residency and stop artwork work before play.
- Scan nested SD and NAS ROM directories without changing save identity, core configuration, audio settings or the Stable release.

## v1.0.1-ART2 (hardware-test preview)

- Accept larger RomM PNG exports. Decode scanlines to thumbnail size instead of allocating a full-size framebuffer, and cache only the reduced image.
- Show a reason on the List cover placeholder so a missing filename can be distinguished from connection and format failures.

## v1.0.1-ART3 (hardware-test preview)

- Enlarge artwork in List and Grid without stretching or cropping.
- Add signed SMB downloads and missing-only downloads under Settings → NAS / SMB.
- Preserve original PNGs under /roms/n64/covers/, including subfolders. Protect manually installed or edited covers and report progress, errors and cancellation.

## v1.0.1-ART4 (hardware-test preview)

- Remove the 512 MiB total per SMB cover download run.
- Check free SD space for each cover, reserve 32 MiB when measurable, and keep completed covers if the card runs low or the user cancels.
