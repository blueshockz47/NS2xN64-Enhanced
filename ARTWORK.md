# NS2x Universal Artwork · N64 ART4 preview

ART4 is a hardware-test build. The published v1.0.0-Stable tag and release are unchanged. The application NRO uses the same folder and leaves settings, saves and save states in place. If needed, put back the Stable NRO without replacing the app directory.

## Setup

When NAS settings are already configured, the app automatically uses that host for HTTP on port 8095 and the existing signed SMB connection settings for artwork. It looks for covers for **both** SD and NAS games. You can also use HTTP independently, without setting up SMB. Create /switch/NS2xN64/artwork.conf from [artwork.conf.example](artwork.conf.example). Set nas_host or http_base to your trusted LAN address. Use smb_share and smb_directory if the artwork sits somewhere other than the existing ROM share's Artwork directory. HTTP uses no SMB credentials. An SMB host override is not allowed to forward the existing credentials to a different host. No writes are made to SMB or HTTP.

A file called Region/Mario Kart 64 (USA).z64 matches Region/Mario Kart 64 (USA).png. Case, spaces and punctuation are preserved. For art, the platform's NAS folder name is stripped when it forms the first part of the ROM path. The default HTTP pattern is /covers/n64/Region/Mario%20Kart%2064%20%28USA%29.png; /covers/Region/... is also tried for exports without a platform prefix. HTTP filenames and directory components are URL encoded. Override http_root and http_platform to suit your export. SMB examples include Artwork/Nintendo 64/Region/Mario Kart 64 (USA).png, Artwork/n64/Region/..., and Artwork/Region/.... You can place PNGs under /roms/n64/covers/ with the same relative path. This folder takes priority. The older /switch/NS2xN64/covers/ location still works as a fallback. No fuzzy title or CRC matching is performed; differently named and missing covers show the placeholder. Leave flat_fallback off unless your library has unique file stems.

In List mode the selected game's cover loads in the right pane. In Grid mode the selected title has first priority; artwork fills in for the rest of the visible page. Press X to rescan and recheck artwork on the visible page; ordinary lookups refresh downloads after 24 hours. If the NAS is offline, previously cached covers remain available. The List view reports whether a cover is missing, rejected, oversized, unreadable, or unreachable. Disable the feature with enabled=0.

## Download covers to the SD card

Open Settings with Y and go to NAS / SMB. Save working SMB credentials before starting.
- **Download Covers from SMB** downloads available PNGs for SD and NAS games and refreshes previous downloads that the app can verify have not been edited.
- **Download Missing Covers** fills empty spots in /roms/n64/covers/ and skips all existing files there. Covers previously seen only in the temporary artwork cache can still be downloaded into this permanent folder.

The downloads preserve the original PNG bytes and folder hierarchy (for example
/roms/n64/covers/Region/Mario Kart 64 (USA).png). They do not download ROMs,
use HTTP, or write to the NAS. Existing manually installed or edited covers are
kept. B cancels the job; completed PNGs remain usable offline. There is no per-run byte cap. Downloads stop when the next cover would leave less than 32 MiB free on the card. A later Missing run can pick up where it stopped.

## Bounds and reuse

- src/artwork/artwork.{h,cpp} is independent of the emulator and GL, with a small native SD no-replace adapter. Give it a platform slug, an optional share-folder alias, and a ROM-relative path. Inject a read-only SMB callback and a cache location. HTTP has a separate libcurl adapter, and the GLES view has its own files.
- One worker and one outstanding job; selection debounce and result cancellation keep stale work from being uploaded during fast navigation. At most one texture is uploaded per UI frame. No cover lookup, cache I/O, decode, or upload runs during active emulation.
- Compressed transfers are capped at 24 MiB. PNG dimensions are limited to 8192 per axis and 24 Mi pixels. Scanline decoding avoids a full-size RGBA framebuffer, including for Adam7 images. The disk cache stores downscaled thumbnails rather than full-size downloads. Thumbnails are at most 352×256. The display retains at most twelve textures, about 4.13 MiB of RGBA texture pixels. Thumbnail cache trimmed to 128 MiB/2048 entries under normal operation. Corrupt downloads never replace valid cache files.
- The ROM browser retains nested identities and caps scanning at eight directory levels, 256 directories, 8,192 entries and 1,024 ROMs. Copy to SD retains Stable's flat copy layout and refuses to overwrite an existing file.
- Network discovery here means deriving the artwork endpoint from existing NAS settings, not probing the LAN. Use HTTP only on your trusted LAN or use signed SMB.

## Verification

Run tools/test-artwork.sh with host libpng and libcurl installed. It exercises URL encoding, redirects, file limits, nested lookup, missing artwork, cache restart/expiry/refresh, replacement and cancellation with synthetic images served on loopback. The signed SMB fixture and host test exercise the pinned libsmb2 path, including real nested cover reads. See DEVELOPMENT.md for host linking. tests/artwork_gl_test.cpp exercises the shared GLES shader with the artwork worker and gallery, and tests/gl_refresh_test.cpp checks the existing gameplay rendering path. ART2 displayed both SD and NAS covers on Switch 2. ART3 saved artwork on Switch 2. ART4 removes the old batch cap; a host test writes past it and exercises the low-space stop.
