#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
root="$(pwd)/../.."
test -f "$root/remaster/entity-culling/CMakeLists.txt"
cxx="${CXX:-$(command -v g++-14 || command -v g++)}"
mkdir -p ../../build/ci/entity-culling-linux
"$cxx" --version | head -n 1
"$cxx" -std=c++17 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
  -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all \
  -I src tests/test_culling.cpp \
  -o ../../build/ci/entity-culling-linux/test_culling
"$cxx" -std=c++17 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
  -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all \
  -I src tests/test_adapter.cpp \
  -o ../../build/ci/entity-culling-linux/test_adapter
../../build/ci/entity-culling-linux/test_culling
../../build/ci/entity-culling-linux/test_adapter

"$cxx" -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -I src tests/test_culling.cpp -o ../../build/ci/entity-culling-linux/test_culling_cxx20
../../build/ci/entity-culling-linux/test_culling_cxx20
