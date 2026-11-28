#!/bin/bash
# Build (if needed) and launch Apex Velocity.
# Optional environment overrides:
#   QT_PREFIX  - Qt 6 install prefix (e.g. ~/Qt/6.11.1/gcc_64). Not needed if Qt6 is
#                installed system-wide (e.g. `apt install qt6-base-dev qt6-multimedia-dev`).
#   BUILD_DIR  - build directory (default: ./build)
set -euo pipefail

DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" >/dev/null 2>&1 && pwd )"
cd "$DIR"

BUILD_DIR="${BUILD_DIR:-build}"
CMAKE_ARGS=(-B "$BUILD_DIR" -S .)

if command -v ninja >/dev/null 2>&1; then
    CMAKE_ARGS+=(-G Ninja)
fi
if [ -n "${QT_PREFIX:-}" ]; then
    CMAKE_ARGS+=(-DCMAKE_PREFIX_PATH="$QT_PREFIX")
fi

if [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
    cmake "${CMAKE_ARGS[@]}"
fi
echo "Building Apex Velocity..."
cmake --build "$BUILD_DIR" --target ApexVelocity   # incremental, cheap when up to date

echo "Launching Apex Velocity..."
exec "./$BUILD_DIR/ApexVelocity" "$@"
