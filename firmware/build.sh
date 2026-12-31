#!/bin/sh
# Builds the firmware on Linux.
#   ./build.sh            build only
#   ./build.sh --flash    build, then flash through the ST-Link with OpenOCD
set -e
cd "$(dirname "$0")"
cmake -S . -B build/linux -DCMAKE_TOOLCHAIN_FILE="$PWD/toolchain.cmake" ${CUBE_F4:+"-DCUBE_F4=$CUBE_F4"}
cmake --build build/linux --parallel "$(nproc)"
if [ "$1" = "--flash" ]; then
  openocd -f interface/stlink.cfg -f target/stm32f4x.cfg -c "program build/linux/audio_streamer.elf verify reset exit"
fi
