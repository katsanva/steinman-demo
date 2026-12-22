#!/bin/sh
# Cross-builds build/SteinmanDemo.dll on macOS: clang-cl + lld-link (brew llvm, lld, ninja), the MSVC CRT and Windows
# SDK from xwin in ~/.xwin. Usage: ./build.sh [Debug|Release] (default Debug, the tested one).
set -e
cd "$(dirname "$0")"
[ -f third_party/minhook/CMakeLists.txt ] || git submodule update --init
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/clang-cl-xwin.cmake \
    -DCMAKE_BUILD_TYPE="${1:-Debug}" >/dev/null
cmake --build build
