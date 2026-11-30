#!/bin/sh
set -eu
command -v glslangValidator >/dev/null || { echo 'glslangValidator not installed; lexical smoke is still run by CI'; exit 0; }
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
for f in "$root"/shaders/*.frag "$root"/shaders/*.glsl; do glslangValidator -V --target-env vulkan1.2 -I"$root" -S frag "$f"; done
