#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
out="../../build/ci/lodfix"
mkdir -p "$out"
flags=(-std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all -g)
"$CXX" "${flags[@]}" -Iinclude tests/test_lod_policy.cpp -o "$out/test_lod_policy"
"$out/test_lod_policy"
"$CXX" -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -Iinclude tests/test_lod_policy.cpp -o "$out/test_lod_policy_cxx20"
"$out/test_lod_policy_cxx20"
