#!/usr/bin/env bash
# Compile the exact shader sources loaded by the renderer, using the same
# command shape as VulkanShader.cpp. Run from the package/game root.
set -euo pipefail
ROOT="${1:-.}"
INVENTORY="${2:-$ROOT/remaster/ci/shader-paths.txt}"
VALIDATOR="${GLSLANG_VALIDATOR:-$ROOT/glslangValidator.exe}"
[ -d "$ROOT" ] || { echo "compile-shaders: package root not found: $ROOT" >&2; exit 1; }
[ -f "$INVENTORY" ] || { echo "compile-shaders: inventory not found: $INVENTORY" >&2; exit 1; }
[ -f "$VALIDATOR" ] || { echo "compile-shaders: glslangValidator not found: $VALIDATOR" >&2; exit 1; }
"$VALIDATOR" --version
TMP="$(mktemp -d "${TMPDIR:-/tmp}/remaster-glslang.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT
count=0
while IFS= read -r rel; do
  case "$rel" in ''|\#*) continue ;; esac
  src="$ROOT/$rel"
  [ -f "$src" ] || { echo "compile-shaders: missing shader: $rel" >&2; exit 1; }
  stage="${rel##*.}"
  case "$stage" in comp|vert|frag|rgen|rchit|rahit|rmiss) ;; *) echo "compile-shaders: unsupported stage extension: $rel" >&2; exit 1 ;; esac
  out="$TMP/${rel//\//_}.spirv"
  echo "glslangValidator -e main -S $stage -V --target-env vulkan1.2 -o $out $rel"
  (cd "$ROOT" && "$VALIDATOR" -e main -S "$stage" -V --target-env vulkan1.2 -o "$out" "$rel")
  count=$((count + 1))
done < "$INVENTORY"
echo "compile-shaders: PASS ($count shaders)"
