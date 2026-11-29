#!/usr/bin/env bash
# Runs every remaster module's ci-linux.sh (portable tests: GCC + sanitizers,
# Python tools, GLSL compile checks). On CI it first installs glslang and a
# Python venv with numpy/pillow; locally it uses whatever is installed.
set -uo pipefail
cd "$(git rev-parse --show-toplevel)" || exit 1

if [ -n "${CI:-}" ]; then
  echo "=== setup ==="
  if ! command -v glslangValidator >/dev/null 2>&1; then
    sudo apt-get update -qq && sudo apt-get install -y -qq glslang-tools >/dev/null
  fi
  venv="${RUNNER_TEMP:-/tmp}/remaster-venv"
  if python3 -m venv "$venv"; then
    # shellcheck disable=SC1091
    . "$venv/bin/activate"
    python -m pip install --quiet --upgrade pip numpy pillow
  else
    python3 -m pip install --quiet --user --break-system-packages numpy pillow || true
  fi
  sudo sysctl vm.mmap_rnd_bits=28 >/dev/null 2>&1 || true  # ASan vs high mmap entropy kernels
fi
command -v glslangValidator >/dev/null 2>&1 && glslangValidator --version | head -n 1 || echo "glslangValidator: not installed"
python3 --version

fail=0
mapfile -t scripts < <(find remaster -name ci-linux.sh -type f | sort)
for s in "${scripts[@]}"; do
  echo
  echo "=== $s ==="
  if bash "$s"; then echo "--- PASS $s"; else echo "--- FAIL $s"; fail=1; fi
done
echo
[ "$fail" -eq 0 ] && echo "ALL LINUX CHECKS PASSED" || echo "SOME LINUX CHECKS FAILED"
exit "$fail"
