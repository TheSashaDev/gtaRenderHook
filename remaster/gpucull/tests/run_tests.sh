#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -I. tests/test_gpucull.cpp -o tests/test_gpucull
./tests/test_gpucull
python3 tests/glsl_smoke.py
