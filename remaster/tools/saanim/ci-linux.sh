#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
out=../../../build/ci/saanim
mkdir -p "$out"
flags=(-std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all)
PYTHONPATH=. python3 -m unittest discover -v
"$CXX" "${flags[@]}" -I../../mm/include -I../../ik/include tests/test_samm_db.cpp -o "$out/test_samm_db"
"$CXX" "${flags[@]}" -I../../mm/include -I../../ik/include tests/test_samm_db_malformed.cpp -o "$out/test_samm_db_malformed"
