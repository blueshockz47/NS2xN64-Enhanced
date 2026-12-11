#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/audio_test.cpp -o "$tmp/audio"
"$tmp/audio"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc -DNS2N64_PARSE_ONLY tests/rom_test.cpp src/ns2_smb.cpp -o "$tmp/rom"
"$tmp/rom"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/defaults_test.cpp -o "$tmp/defaults"
"$tmp/defaults"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc -DNS2N64_PARSE_ONLY tests/settings_test.cpp src/settings.cpp src/ns2_smb.cpp -o "$tmp/settings"
"$tmp/settings"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/pacing_test.cpp -o "$tmp/pace"
"$tmp/pace"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc -DNS2N64_PARSE_ONLY tests/sd_copy_test.cpp src/sd_copy.cpp src/ns2_smb.cpp -o "$tmp/copy"
"$tmp/copy"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/frontend_test.cpp -o "$tmp/frontend"
"$tmp/frontend"
if [[ $# -ge 1 ]]; then python3 tests/renderer_policy_test.py "$1"; fi
if [[ $# -ge 2 ]]; then
 g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/catalog_test.cpp -o "$tmp/catalog"
 "$tmp/catalog" "$2"
fi
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/save_states_test.cpp src/save_states.cpp -o "$tmp/states"
"$tmp/states"
