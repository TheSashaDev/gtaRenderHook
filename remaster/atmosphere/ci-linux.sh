#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
OUT=../../build/ci/atmosphere
mkdir -p "$OUT"
"$CXX" -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS \
  -fsanitize=address,undefined -fno-sanitize-recover=all -g tests/test_atmosphere.cpp -o "$OUT/test_atmosphere_san"
"$OUT/test_atmosphere_san"
"$CXX" -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror tests/test_atmosphere.cpp -o "$OUT/test_atmosphere_o3"
"$OUT/test_atmosphere_o3"
python3 tests/glsl_smoke.py
echo "atmosphere: OK"
