#!/bin/bash
set -euo pipefail

WINDOWS_CROSS=0
APPLE_CROSS=0
LEAK_DETECTOR=0
EXTRA_CMAKE_ARGS=()

while [[ $# -gt 0 ]]; do
    case "$1" in
        -w|--windows)
            WINDOWS_CROSS=1
            shift
            ;;
        -a|--apple)
            APPLE_CROSS=1
            shift
            ;;
        -l|--leak-detector)
            LEAK_DETECTOR=1
            shift
            ;;
        --)
            shift
            EXTRA_CMAKE_ARGS+=("$@")
            break
            ;;
        *)
            EXTRA_CMAKE_ARGS+=("$1")
            shift
            ;;
    esac
done

if [[ "$WINDOWS_CROSS" -eq 1 ]]; then
    BUILD_DIR="./build-win64"
    CMAKE_ARGS=(
        -DCMAKE_TOOLCHAIN_FILE="../cmake/toolchain-mingw64.cmake"
        -DWINDOWS_CROSS_COMPILE=ON
    )
else
    BUILD_DIR="./build"
    CMAKE_ARGS=()
fi

if [[ "$LEAK_DETECTOR" -eq 1 ]]; then
    if [[ "$WINDOWS_CROSS" -eq 1 ]]; then
        echo "Warning: --leak-detector is not supported with --windows; skipping ENABLE_LEAK_DETECTOR." >&2
    else
        BUILD_DIR="${BUILD_DIR}-leak"
        CMAKE_ARGS+=(-DENABLE_LEAK_DETECTOR=ON)
    fi
fi

mkdir -p "$BUILD_DIR"
cmake -S . -B "$BUILD_DIR" "${CMAKE_ARGS[@]}" "${EXTRA_CMAKE_ARGS[@]}"
cmake --build "$BUILD_DIR" -j"$(nproc)"
