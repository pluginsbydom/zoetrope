#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

[ -f build-ninja/CTestTestfile.cmake ] || { echo "Run scripts/build.sh first." >&2; exit 1; }
ctest --test-dir build-ninja --output-on-failure
