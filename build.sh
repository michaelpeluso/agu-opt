#!/usr/bin/env bash
# build.sh
# Configure (if needed), build, and run the unit tests. Requires CMake and a
# C++17 compiler (g++ or clang++) on PATH -- on Windows, run this from WSL,
# since the project has no MSVC dependency.
#
#   ./build.sh          build + run unit_tests
#   ./build.sh --clean  wipe build/ first, then build + run
#   ./build.sh --build  build only, skip running
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

if ! command -v cmake >/dev/null 2>&1; then
    echo "error: cmake not found." >&2
    echo "Install CMake and a C++17 compiler (g++ or clang++) and try again." >&2
    echo "On Windows, run this from WSL." >&2
    exit 1
fi

RUN_TESTS=1
for arg in "$@"; do
    case "$arg" in
        --clean) echo "==> Removing build/"; rm -rf build ;;
        --build) RUN_TESTS=0 ;;
        *) echo "unknown argument: $arg" >&2; exit 1 ;;
    esac
done

if [ ! -f build/CMakeCache.txt ]; then
    echo "==> Configuring..."
    cmake -B build -DCMAKE_BUILD_TYPE=Release
fi

echo "==> Building..."
cmake --build build

if [ "$RUN_TESTS" -eq 1 ]; then
    echo "==> Running unit_tests..."
    ./build/unit_tests
fi
