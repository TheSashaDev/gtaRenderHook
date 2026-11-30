#!/usr/bin/env bash
set -euo pipefail
arch="$1"; config="$2"
root="$(pwd)"
test -f "$root/remaster/entity-culling/CMakeLists.txt"
cmake -S remaster/entity-culling -B "build/ci/entity-culling-$arch" -A "$arch"
cmake --build "build/ci/entity-culling-$arch" --config "$config"
ctest --test-dir "build/ci/entity-culling-$arch" -C "$config" --output-on-failure
if [[ "$arch" == "Win32" ]]; then
  mkdir -p build/artifacts
  cp "build/ci/entity-culling-$arch/$config/entity-culling.asi" build/artifacts/entity-culling.asi
fi
