#!/bin/bash
# Build, test and install the plugins for the current user, then validate the Audio Units.
# Extra arguments go to CMake.
set -euo pipefail
cd "$(dirname "$0")/.."

cmake -S . -B build -G Ninja -DTAQUERIA_INSTALL=ON "$@"
cmake --build build
ctest --test-dir build --output-on-failure

# Make macOS notice new or changed Audio Units.
killall -9 AudioComponentRegistrar 2>/dev/null || true
sleep 2

validate() {
    if auval -v "$1" "$2" Bdoy > "build/auval-$2.log" 2>&1; then
        echo "auval $3: passed"
    else
        echo "auval $3: FAILED, see build/auval-$2.log"
        return 1
    fi
}
failed=0
validate aufx Coml Comal || failed=1
validate aumu Trmp Trompo || failed=1
validate aumi Milp Milpa || failed=1
validate aufx Mcha Macha || failed=1
validate aufx Trtl Tortillera || failed=1
validate aumu Mlcj Molcajete || failed=1
exit $failed
