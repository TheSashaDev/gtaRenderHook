#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p ../../../build/ci/saproc
PYTHONPATH=. python3 -m unittest discover -s tests -v | tee ../../../build/ci/saproc/test.log
