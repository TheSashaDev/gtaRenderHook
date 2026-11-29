#!/usr/bin/env bash
# samm runtime: MSVC build + tests. Usage: ci-msvc.sh <Win32|x64> <Release|Debug>
# Debug only builds (MSVC debug iterators allocate, which the allocation tests count).
set -euo pipefail
arch="$1"; config="$2"
cmake -S remaster/mm -B "build/ci/mm-$arch" -A "$arch"
cmake --build "build/ci/mm-$arch" --config "$config" --parallel
if [ "$config" = "Release" ]; then
  ctest --test-dir "build/ci/mm-$arch" -C "$config" --output-on-failure
fi
