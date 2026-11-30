#!/usr/bin/env bash
set -euo pipefail
# Run from any directory; CMake itself is invoked from repository root.
arch="${1:-Win32}"; config="${2:-Release}"
case "$arch" in Win32|x64) ;; *) echo "arch must be Win32 or x64" >&2; exit 2;; esac
case "$config" in Release|Debug) ;; *) echo "config must be Release or Debug" >&2; exit 2;; esac
cd "$(dirname "$0")/../.."
cmake -S remaster/telemetry -B "build/ci/telemetry-$arch" -A "$arch" -D CMAKE_MSVC_RUNTIME_LIBRARY='MultiThreaded$<$<CONFIG:Debug>:Debug>'
cmake --build "build/ci/telemetry-$arch" --config "$config" --parallel
if [[ "$config" == Release ]]; then ctest --test-dir "build/ci/telemetry-$arch" -C Release --output-on-failure; fi
if [[ "$arch" == Win32 ]]; then mkdir -p build/artifacts; cp "build/ci/telemetry-$arch/$config/remaster_telemetry.asi" build/artifacts/; fi
