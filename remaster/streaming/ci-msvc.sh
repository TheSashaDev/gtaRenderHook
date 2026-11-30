#!/usr/bin/env bash
set -euo pipefail
arch="${1:-x64}"
config="${2:-Release}"
cd "$(dirname "$0")/../.."
cmake -S remaster/streaming -B "build/ci/streaming-$arch" -A "$arch"
cmake --build "build/ci/streaming-$arch" --config "$config" --parallel
if [[ "$config" == "Release" ]]; then
    ctest --test-dir "build/ci/streaming-$arch" --build-config Release --output-on-failure
fi
