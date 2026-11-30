#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
OUT=../../build/ci/streaming
mkdir -p "$OUT"
"$CXX" -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
    -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all -g \
    -Iinclude tests/test_streaming.cpp -pthread -o "$OUT/test_streaming"
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 "$OUT/test_streaming"
"$CXX" -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
    -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all -g \
    -Iinclude tests/test_windows_macros.cpp -pthread -o "$OUT/test_windows_macros"
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 "$OUT/test_windows_macros"
"$CXX" -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
    -Iinclude tests/test_streaming.cpp -pthread -o "$OUT/test_streaming-cxx20"
"$OUT/test_streaming-cxx20"
"$CXX" -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
    -D_GLIBCXX_ASSERTIONS -fsanitize=thread -g -Iinclude tests/test_streaming.cpp \
    -pthread -o "$OUT/test_streaming-tsan"
TSAN_OPTIONS=halt_on_error=1 "$OUT/test_streaming-tsan"
