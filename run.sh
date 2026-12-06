#!/usr/bin/env bash
# One command from a clean checkout: configure, build, test, then run the sample.
#
#   ./run.sh                 uses the "release" preset (see CMakePresets.json)
#   PRESET=dev ./run.sh      Debug build
#   PRESET=asan ./run.sh     ASan + UBSan build (needs a toolchain with sanitizer runtimes)
#
# Requirements: bash, CMake (declared minimum 3.20), Ninja, a C++20 compiler, git and network
# access (first configure downloads the pinned GoogleTest and nlohmann/json).
# Actually tested: CMake 4.5.1, Ninja 1.13.2, GCC 16.2.0 (MSYS2 UCRT64) and Clang 23.1.3 (MSYS2 CLANG64)
# on Windows 11. Older compilers/CMake and Linux have NOT been tested.
# Set CXX to choose the compiler. Exits non-zero if the build, any test, or the sample run fails.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

PRESET="${PRESET:-release}"

cmake --preset "${PRESET}"
cmake --build --preset "${PRESET}"
ctest --preset "${PRESET}"

echo
echo "---- ./build/${PRESET}/yubi_cli data/sample_bonds.json"
"./build/${PRESET}/yubi_cli" data/sample_bonds.json
