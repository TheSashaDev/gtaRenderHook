#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
OUT=../../build/ci/gpucull
mkdir -p "$OUT"
"$CXX" -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS \
  -fsanitize=address,undefined -fno-sanitize-recover=all -g -I. tests/test_gpucull.cpp -o "$OUT/test_gpucull_san"
"$OUT/test_gpucull_san"
"$CXX" -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -I. tests/test_gpucull.cpp -o "$OUT/test_gpucull_o3"
"$OUT/test_gpucull_o3"
python3 tests/glsl_smoke.py
echo "gpucull: OK"
