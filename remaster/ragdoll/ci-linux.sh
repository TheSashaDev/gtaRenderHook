#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
out=../../build/ci/ragdoll
mkdir -p "$out"
flags=(-std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all)
"$CXX" "${flags[@]}" -Iinclude tests/test_ragdoll.cpp -o "$out/test_ragdoll"
"$out/test_ragdoll"
if command -v cmake >/dev/null 2>&1; then
  cmake -S . -B "$out/jolt-build" -DSARAGDOLL_FETCH_JOLT=ON -DTARGET_UNIT_TESTS=OFF -DTARGET_SAMPLES=OFF
  cmake --build "$out/jolt-build" --parallel
  ctest --test-dir "$out/jolt-build" --output-on-failure
else
  echo "cmake not found: skipping Jolt backend build"
fi

"$CXX" -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -Iinclude tests/test_ragdoll.cpp -o "$out/test_ragdoll_cxx20"
"$out/test_ragdoll_cxx20"
