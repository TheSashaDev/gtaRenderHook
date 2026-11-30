#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
out="../../build/ci/telemetry"
mkdir -p "$out"
flags=(-std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all -g)
"$CXX" "${flags[@]}" -Iinclude tests/test_telemetry.cpp -o "$out/test_telemetry"
"$out/test_telemetry"
"$CXX" -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -Iinclude tests/test_telemetry.cpp -o "$out/test_telemetry_cxx20"
"$out/test_telemetry_cxx20"
PYTHONPATH=../tools/saperf python3 -m unittest discover -s ../tools/saperf/tests -v
