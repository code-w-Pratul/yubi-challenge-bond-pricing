#!/usr/bin/env bash
# One command from a clean checkout: configure, build, test, then run the sample.
#
#   ./run.sh                 build + test, then price data/sample_bonds.json
#   ./run.sh my_bonds.json   build + test, then price your own request file instead
#   PRESET=dev ./run.sh      Debug build with -Werror (the release preset does not use -Werror)
#
# Requirements: bash, CMake (declared minimum 3.20), Ninja, a C++20 compiler, and network access on
# the first configure (it downloads three pinned, SHA-256-checked archives: GoogleTest,
# nlohmann/json, and Google Benchmark only for the bench preset).
# Actually tested: CMake 4.5.1, Ninja 1.13.2, GCC 16.2.0 (MSYS2 UCRT64) and Clang 23.1.3 (MSYS2 CLANG64)
# on Windows 11. Linux is exercised only by the GitHub Actions workflow in .github/workflows/ci.yml.
# Exits non-zero if the build, any test, or the pricing run fails.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

PRESET="${PRESET:-release}"
INPUT="${1:-data/sample_bonds.json}"

cmake --preset "${PRESET}"
cmake --build --preset "${PRESET}"
ctest --preset "${PRESET}"

echo
echo "---- ./build/${PRESET}/yubi_cli ${INPUT}"
"./build/${PRESET}/yubi_cli" "${INPUT}"
