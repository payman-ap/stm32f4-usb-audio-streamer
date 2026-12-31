#!/bin/sh
# Builds the app on Linux.
#   ./build.sh                       uses the Qt that CMake finds
#   ./build.sh ~/Qt/6.8.3/gcc_64     uses this Qt
set -e
cd "$(dirname "$0")"
[ -n "$1" ] && set -- "-DCMAKE_PREFIX_PATH=$1"
cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build build/linux --parallel "$(nproc)"
echo "Ready: $PWD/build/linux/AudioStreamer"
