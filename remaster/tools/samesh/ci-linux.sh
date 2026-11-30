#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
OUT=../../../build/ci/samesh
rm -rf "$OUT"
mkdir -p "$OUT"
COMMON=(-std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all -g)
"$CXX" "${COMMON[@]}" samesh/native/samesh_native.cpp samesh/native/native_test.cpp -o "$OUT/native_test"
ASAN_OPTIONS=detect_leaks=1 "$OUT/native_test"
"$CXX" -O2 -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fPIC -shared samesh/native/samesh_native.cpp -o "$OUT/libsamesh_native.so"
PYTHONPATH=. SAMESH_NATIVE_LIB="$PWD/$OUT/libsamesh_native.so" python3 -m unittest discover -v
PYTHONPATH=. SAMESH_BACKEND=python env -u SAMESH_NATIVE_LIB python3 -m unittest discover -v
find . -type d -name __pycache__ -prune -exec rm -rf {} +
