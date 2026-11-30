#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
PYTHONPATH=.:../satools:../satex:../samesh:../saseams python3 -m unittest discover -v
find . -type d -name __pycache__ -prune -exec rm -rf {} +
