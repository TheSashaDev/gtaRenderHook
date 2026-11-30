#!/bin/sh
set -eu
command -v glslangValidator >/dev/null || { echo 'glslangValidator not installed' >&2; exit 77; }
for shader in "$(dirname "$0")/../shaders"/*.comp; do glslangValidator -V --target-env vulkan1.2 -I"$(dirname "$0")/.." "$shader"; done
