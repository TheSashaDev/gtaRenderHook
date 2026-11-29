#!/usr/bin/env bash
# Runs every remaster module's ci-msvc.sh for one architecture/configuration.
# Usage: msvc.sh <Win32|x64> <Release|Debug>. Modules copy finished plugins
# (.asi/.dll) into build/artifacts/ for upload.
set -uo pipefail
cd "$(git rev-parse --show-toplevel)" || exit 1
arch="${1:?usage: msvc.sh <Win32|x64> <Release|Debug>}"
config="${2:?usage: msvc.sh <Win32|x64> <Release|Debug>}"
mkdir -p build/artifacts
cmake --version | head -n 1

fail=0
mapfile -t scripts < <(find remaster -name ci-msvc.sh -type f | sort)
for s in "${scripts[@]}"; do
  echo
  echo "=== $s ($arch $config) ==="
  if bash "$s" "$arch" "$config"; then echo "--- PASS $s"; else echo "--- FAIL $s"; fail=1; fi
done
echo
[ "$fail" -eq 0 ] && echo "ALL MSVC CHECKS PASSED ($arch $config)" || echo "SOME MSVC CHECKS FAILED ($arch $config)"
exit "$fail"
