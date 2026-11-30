#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT="$PWD"
OUT="../../../build/ci/sahlod"
rm -rf "$OUT"; mkdir -p "$OUT"
PYTHONPATH="$ROOT/../satools:$ROOT/../samesh:$ROOT/../satex:$ROOT/../sapipe:$ROOT" python -m unittest discover -s tests -v >"$OUT/tests.log"
PYTHONPATH="$ROOT/../satools:$ROOT/../samesh:$ROOT/../satex:$ROOT/../sapipe:$ROOT" python -m py_compile sahlod/*.py
