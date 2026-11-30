#!/usr/bin/env bash
# Unified animation ASI (motion matching + foot IK). Usage: ci-msvc.sh <Win32|x64> <Release|Debug>
# The plugin is 32-bit only; x64 builds the portable tests only. Debug only builds.
set -euo pipefail
arch="$1"; config="$2"
cmake -S remaster/anim-asi -B "build/ci/anim-asi-$arch" -A "$arch"
cmake --build "build/ci/anim-asi-$arch" --config "$config" --parallel
if [ "$config" = "Release" ]; then
  ctest --test-dir "build/ci/anim-asi-$arch" -C "$config" --output-on-failure
fi
if [ "$arch" = "Win32" ]; then
  mkdir -p build/artifacts
  cp "build/ci/anim-asi-$arch/$config/remaster_anim.asi" build/artifacts/
fi
