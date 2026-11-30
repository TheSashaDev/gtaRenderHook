#!/usr/bin/env bash
set -euo pipefail
arch="${1:?usage: ci-msvc.sh <Win32|x64> <Release|Debug>}"; config="${2:?usage: ci-msvc.sh <Win32|x64> <Release|Debug>}"
cmake -S remaster/ragdoll -B "build/ci/ragdoll-$arch" -A "$arch" -DCMAKE_MSVC_RUNTIME_LIBRARY='MultiThreaded$<$<CONFIG:Debug>:Debug>'
cmake --build "build/ci/ragdoll-$arch" --config "$config" --parallel
if [ "$config" = Release ]; then ctest --test-dir "build/ci/ragdoll-$arch" -C "$config" --output-on-failure; fi
