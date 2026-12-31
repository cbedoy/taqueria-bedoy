#!/bin/bash
# Refresh site/data (parameters, presets and screenshots) from the compiled plugins.
set -euo pipefail
cd "$(dirname "$0")/.."

[ -f build/CMakeCache.txt ] || cmake -S . -B build -G Ninja
cmake --build build
find build/plugins -name '*Check' -type f -perm -u+x | while read -r check; do
    "$check" --export site/data
done
