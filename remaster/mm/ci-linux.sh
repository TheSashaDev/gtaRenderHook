#!/usr/bin/env bash
# samm motion-matching runtime: GCC with ASan + UBSan + libstdc++ assertions (C++17),
# C++20 -O3, plus the 54k-frame search benchmark.
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
"$CXX" --version | head -n 1
out=../../build/ci/mm
mkdir -p "$out"
warn=(-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
# GCC -O3 false positive on the counting operator new/delete in test_review.
if [[ "$CXX" == *g++* || "$CXX" == *gcc* ]]; then warn+=(-Wno-mismatched-new-delete); fi
for t in test_samm test_review; do
  "$CXX" -std=c++17 -O1 -g "${warn[@]}" -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I include -I ../ik/include "tests/$t.cpp" -o "$out/$t"
  "$out/$t"
  "$CXX" -std=c++20 -O3 "${warn[@]}" -I include -I ../ik/include "tests/$t.cpp" -o "$out/${t}20"
  "$out/${t}20"
done
"$CXX" -std=c++17 -O2 "${warn[@]}" -I include -I ../ik/include tests/benchmark_54k.cpp -o "$out/benchmark_54k"
"$out/benchmark_54k"
