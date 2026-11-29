#!/usr/bin/env bash
# saik IK core: GCC with ASan + UBSan + libstdc++ assertions (C++17), C++20 -O3, fuzz seeds.
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
"$CXX" --version | head -n 1
out=../../build/ci/ik
mkdir -p "$out"
warn=(-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wdouble-promotion -Werror)
src=(tests/test_saik.cpp tests/minmax_macro_guard.cpp)
"$CXX" -std=c++17 -O2 -g "${warn[@]}" -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all \
  -I include "${src[@]}" -o "$out/test_saik"
"$out/test_saik"
for seed in 1 2 3 4 5 6 7 8 9 10; do "$out/test_saik" $((seed * 7919)); done
"$CXX" -std=c++20 -O3 "${warn[@]}" -I include "${src[@]}" -o "$out/test_saik20"
"$out/test_saik20"
"$out/test_saik20" 104729
