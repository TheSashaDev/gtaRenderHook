#!/usr/bin/env bash
# Run from the repo root: bash remaster/tools/samesh/ci-msvc.sh <Win32|x64> <Release|Debug>
set -euo pipefail
if [[ $# -ne 2 ]]; then echo "usage: $0 <Win32|x64> <Release|Debug>" >&2; exit 2; fi
arch="$1"; config="$2"
cmake -S remaster/tools/samesh/samesh/native -B "build/ci/samesh-native-$arch" -A "$arch"
cmake --build "build/ci/samesh-native-$arch" --config "$config"
if [[ "$config" == Release ]]; then
  mkdir -p build/artifacts/tools
  cp "build/ci/samesh-native-$arch/$config/samesh_native.dll" "build/artifacts/tools/samesh_native-$arch.dll"
fi
