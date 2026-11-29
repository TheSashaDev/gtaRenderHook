#!/usr/bin/env bash
# saik IK core: MSVC /W4 /WX /permissive- build + tests. Usage: ci-msvc.sh <Win32|x64> <Release|Debug>
set -euo pipefail
arch="$1"; config="$2"
cmake -S remaster/ik -B "build/ci/ik-$arch" -A "$arch"
cmake --build "build/ci/ik-$arch" --config "$config"
ctest --test-dir "build/ci/ik-$arch" -C "$config" --output-on-failure
