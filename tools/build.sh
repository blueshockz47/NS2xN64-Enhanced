#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
P=8623e490a8773fcb6c10f424cebbdb0ac44e88ea
S=306b5ddd8d6048d9d77e1ae194b12abe617f156e
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export PORTLIBS_PATH="$DEVKITPRO/portlibs"
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
JOBS="${JOBS:-8}"
NX="$DEVKITPRO/libounce";P1="$PORTLIBS_PATH/switch";P2="$PORTLIBS_PATH/switch2"
test -f "$NX/switch.specs"
mkdir -p vendor build/romfs dist
pin(){
  local path="$1" url="$2" commit="$3"
  test -d "$path/.git" || git init -q "$path"
  git -C "$path" cat-file -e "$commit^{commit}" 2>/dev/null || git -C "$path" fetch --quiet --depth=1 "$url" "$commit"
  git -C "$path" checkout --quiet --detach "$commit"
  if [ "$path" = vendor/mupen64plus ]; then
    for patch in $(printf '%s\n' patches/*.patch | sort -r); do
      if git -C "$path" apply --reverse --check "$PWD/$patch" 2>/dev/null; then
        git -C "$path" apply --reverse "$PWD/$patch"
      fi
    done
  fi
  test -z "$(git -C "$path" status --porcelain --untracked-files=no)"
}
bundled="${NS64_BUNDLED_SOURCES:-0}"
if test "$bundled" = 1; then
  (cd delivery/vendor-src; sha256sum -c SHA256SUMS)
  # Independent directories, so archived builds cannot overwrite Git checkouts.
  M=build/mupen-bundled
  if ! test -f "$M/.ns64-patched"; then
    test ! -e "$M"
    mkdir -p "$M"
    tar -xf delivery/vendor-src/mupen64plus-8623e49.tar.gz -C "$M" --strip-components=1
    touch "$M/.ns64-patched"
  fi
  for patch in patches/*.patch; do
    test -f "$M/.${patch##*/}" && continue
    # Baseline archives are pristine; the sentinel binds patches to this build tree.
    patch -d "$M" -p1 < "$patch"
    touch "$M/.${patch##*/}"
  done
else
  M=vendor/mupen64plus
fi
test -f "$P2/lib/kaihen-jit.o" && test -f "$P2/include/kaihen.h"
if test "$bundled" != 1; then
  pin "$M" https://github.com/libretro/mupen64plus-libretro-nx.git "$P"
  for patch in patches/*.patch; do git -C "$M" apply "$PWD/$patch"; done
fi
# Switching from a cached-interpreter build requires a clean core build.
marker="$M/.ns64-kaihen-jit-build"
if ! test -f "$marker"; then make -C "$M" clean; touch "$marker"; fi
make -C "$M" -j"$JOBS" platform=libnx ARCH=aarch64 LIBNX="$NX" WITH_DYNAREC=aarch64 GLES3=1 HAVE_LTCG=0 CC=aarch64-none-elf-gcc CXX=aarch64-none-elf-g++ CPUOPTS="-O3 -DNDEBUG -fsigned-char -ffast-math -fno-strict-aliasing -fomit-frame-pointer -mcpu=cortex-a78c+crypto -mtp=soft -D__SWITCH2__=1 -I$P2/include"
if test -n "${NS64_SMB_INSTALL:-}"; then
  SMB="$NS64_SMB_INSTALL"
else
  SMBSRC=vendor/libsmb2
  if test "$bundled" = 1; then
    SMBSRC=build/libsmb2-bundled
    mkdir -p "$SMBSRC"
    tar -xf delivery/vendor-src/libsmb2-306b5dd.tar.gz -C "$SMBSRC" --strip-components=1
  else
    pin "$SMBSRC" https://github.com/sahlberg/libsmb2.git "$S"
  fi
  SMB="$PWD/build/smb-install"
  cmake -S "$SMBSRC" -B build/smb -DCMAKE_TOOLCHAIN_FILE="$NX/cmake/Switch2.cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$SMB" -DBUILD_SHARED_LIBS=OFF -DENABLE_GSSAPI=OFF -DENABLE_UTILS=OFF -DENABLE_LIBKRB5=OFF
  cmake --build build/smb --parallel "$JOBS"
  cmake --install build/smb
fi
A=vendor/parallel-n64
AP=c994dee138110a7386e3539d94222c14730a2a50
# Preserve the pinned checkout and use a separate source directory for the
# standalone build (the core otherwise expects the frontend's VFS ABI).
if test "$bundled" != 1; then pin "$A" https://github.com/libretro/parallel-n64.git "$AP"; fi
AM=build/parallel-native
if ! test -f "$AM/.ns64-$AP"; then
  test ! -e "$AM" || { echo "Remove old $AM before rebuilding this pinned core." >&2; exit 1; }
  mkdir -p "$AM"
  if test "$bundled" = 1; then
    tar -xf delivery/vendor-src/parallel-n64-c994dee.tar.gz -C "$AM" --strip-components=1
  else
    git -C "$A" archive "$AP" | tar -xf - -C "$AM"
  fi
  patch -d "$AM" -p1 < patches/parallel-reentry.diff
  sed -i 's/^ifeq ($(STATIC_LINKING),1)$/ifeq ($(STATIC_LINKING),static-with-external-common)/' "$AM/Makefile.common"
  touch "$AM/.ns64-$AP"
fi
if ! test -f "$AM/.ns64-cheat-parser"; then
  patch -d "$AM" -p1 < patches/parallel-cheat-parser.diff
  touch "$AM/.ns64-cheat-parser"
fi
make -C "$AM" -j"$JOBS" platform=libounce ARCH=aarch64 STATIC_LINKING=1 TARGET=parallel_n64_alt.elf parallel_n64_alt.elf
python3 tools/isolate_alt.py aarch64-none-elf-gcc aarch64-none-elf-nm aarch64-none-elf-objcopy "$AM/parallel_n64_alt.elf" build/parallel-core.o

CHEAT_PIN=f215da56a150683005813e6795ed473a4d45bf2f
CHEAT_SHA=d3206c3f5cf57a8ebcc29729837fb9f5c1645a6c571e68aa08a178db2e950b36
catalog=delivery/vendor-src/mupencheat.txt
if ! test -r "$catalog"; then
  mkdir -p build/catalog
  catalog=build/catalog/mupencheat.txt
fi
if ! test -r "$catalog"; then
  curl -fsSL --retry 2 --connect-timeout 12 --max-time 60 \
    "https://raw.githubusercontent.com/mupen64plus/mupen64plus-core/$CHEAT_PIN/data/mupencheat.txt" -o "$catalog.tmp"
  printf '%s  %s\n' "$CHEAT_SHA" "$catalog.tmp" | sha256sum -c
  mv "$catalog.tmp" "$catalog"
fi
python3 tools/make_cheats.py "$catalog" build/romfs/cheats.tsv
cp assets/CHEATS-NOTICE.txt build/romfs/
cp assets/fonts/* build/romfs/
aarch64-none-elf-g++ -std=gnu++17 -O2 -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -ffunction-sections -fdata-sections -D__SWITCH__ -D__SWITCH2__ \
 -I"$NX/include" -I"$P2/include" -I"$P1/include" -I"$P1/include/freetype2" -I"$M/libretro-common/include" -I"$SMB/include" \
 -specs="$NX/switch.specs" -Wl,--gc-sections src/main.cpp src/render.cpp src/ns2_smb.cpp src/settings.cpp src/sd_copy.cpp src/save_states.cpp src/artwork/artwork.cpp src/artwork/http.cpp src/artwork/gallery.cpp \
 -L"$P2/lib" -L"$P1/lib" -L"$NX/lib" -L"$SMB/lib" -Wl,--start-group \
 "$M/mupen64plus_next_libretro_libnx.a" build/parallel-core.o "$P2/lib/kaihen-jit.o" -lsmb2 -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lfreetype -lharfbuzz -lpng16 -lbz2 -lz -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lnx -lm -Wl,--end-group \
 -o build/NS2xN64.elf
version="$(cat VERSION)"
[[ "$version" =~ ^v[0-9]+\.[0-9]+\.[0-9]+-[A-Za-z0-9]+$ && ${#version} -le 15 ]] || {
  echo "VERSION must fit the NRO display metadata (15 bytes)." >&2; exit 1;
}
nacptool --create 'NS2xN64' 'SwitchNest' "$version" build/NS2xN64.nacp
icon=()
if test -s assets/icon.jpg;then icon=(--icon=assets/icon.jpg);fi
elf2nro build/NS2xN64.elf dist/NS2xN64.nro --nacp=build/NS2xN64.nacp --romfsdir=build/romfs "${icon[@]}"
(cd dist; sha256sum NS2xN64.nro > SHA256SUMS)
