#!/usr/bin/env bash
# Unit tests for this Python tool (stdlib unittest, synthetic data only).
set -euo pipefail
cd "$(dirname "$0")"
PYTHONPATH=. python3 -m unittest discover -v
