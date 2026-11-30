#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
OUT="../../build/ci/feature-guard"
mkdir -p "$OUT"
"$CXX" -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all -g -I. feature_guard_test.cpp -o "$OUT/feature_guard_test"
"$OUT/feature_guard_test"
"$CXX" -std=c++20 -O3 -I. feature_guard_test.cpp -o "$OUT/feature_guard_test_cxx20"
"$OUT/feature_guard_test_cxx20"
