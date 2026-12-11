#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
read -r -a flags <<< "${ARTWORK_TEST_CXXFLAGS:--O2}"
read -r -a libs <<< "${ARTWORK_TEST_LIBS:--lpng -lcurl}"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pthread -Isrc "${flags[@]}" \
 tests/artwork_test.cpp src/artwork/artwork.cpp src/artwork/http.cpp "${libs[@]}" -o "$tmp/test"
python3 tests/artwork_fixture.py "$tmp/test" "$tmp/data"
