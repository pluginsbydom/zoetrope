#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

if [ ! -f build-ninja/CMakeCache.txt ] && command -v ninja >/dev/null; then export CMAKE_GENERATOR=Ninja; fi
cmake -S . -B build-ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-ninja --parallel "$(sysctl -n hw.ncpu)"
ctest --test-dir build-ninja --output-on-failure

echo "Artifacts: build-ninja/Zoetrope_artefacts/Release"
