#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
OUT=../../build/ci/pbr-tests
mkdir -p "$OUT"
for std in c++17 c++20; do
  opts=(-std="$std" -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all -g)
  if [[ "$std" == c++20 ]]; then opts+=(-O3); fi
  for test in manifest_order_test protocol_roundtrip_test; do
    "$CXX" "${opts[@]}" "$test.cpp" -o "$OUT/${test}_${std}"
    "$OUT/${test}_${std}"
  done
done
