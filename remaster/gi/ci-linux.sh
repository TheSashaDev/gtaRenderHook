#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
OUT=../../build/ci/gi
mkdir -p "$OUT"
COMMON=(-Iinclude -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all -g)
"$CXX" "${COMMON[@]}" tests/test_ddgi.cpp -o "$OUT/test_ddgi_san"
"$OUT/test_ddgi_san"
"$CXX" -Iinclude -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS tests/test_ddgi.cpp -o "$OUT/test_ddgi_o3"
"$OUT/test_ddgi_o3"
if command -v glslangValidator >/dev/null 2>&1; then
  for shader in shaders/*.rgen shaders/*.rmiss shaders/*.rchit shaders/*.rahit shaders/*.comp; do
    case "$shader" in
      *.rgen) stage=rgen ;;
      *.rmiss) stage=rmiss ;;
      *.rchit) stage=rchit ;;
      *.rahit) stage=rahit ;;
      *.comp) stage=comp ;;
    esac
    glslangValidator -V --target-env vulkan1.2 -S "$stage" -Ishaders -Iinclude "$shader"
  done
else
  echo "glslangValidator not found; shader validation skipped"
fi
