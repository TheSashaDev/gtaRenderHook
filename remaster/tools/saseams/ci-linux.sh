#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
OUT=../../../build/ci/saseams
mkdir -p "$OUT"
PYTHONPATH=.:../satools python3 -m unittest discover -v
"$CXX" -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS \
  -fsanitize=address,undefined -fno-sanitize-recover=all -g tests/test_reference.cpp -o "$OUT/test_reference_san"
"$OUT/test_reference_san"
"$CXX" -std=c++20 -O3 -Wall -Wextra -Werror tests/test_reference.cpp -o "$OUT/test_reference_o3"
"$OUT/test_reference_o3"
python3 tests/glsl_smoke.py
find . -type d -name __pycache__ -prune -exec rm -rf {} +
echo "saseams: OK"
