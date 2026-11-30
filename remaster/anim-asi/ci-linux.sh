#!/usr/bin/env bash
# Unified animation ASI: portable tests with GCC + ASan/UBSan (C++17) and C++20 -O3.
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-$(command -v g++-14 || command -v g++)}"
"$CXX" --version | head -n 1
out=../../build/ci/anim-asi
mkdir -p "$out"
inc=(-I ../ik/include -I ../mm/include -I src)
warn=(-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
extra=()
if [[ "$CXX" == *g++* || "$CXX" == *gcc* ]]; then extra+=(-Wno-mismatched-new-delete); fi
for t in test_mm_controller test_pose_space test_reactions test_ik_pipeline_reactions test_integrated_pipeline test_reaction_providers; do
  "$CXX" -std=c++17 -O1 -g "${warn[@]}" "${extra[@]}" -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -fno-sanitize-recover=all \
    "${inc[@]}" "tests/$t.cpp" -o "$out/$t"
  "$out/$t"
  "$CXX" -std=c++20 -O3 "${warn[@]}" "${extra[@]}" "${inc[@]}" "tests/$t.cpp" -o "$out/${t}20"
  "$out/${t}20"
done
