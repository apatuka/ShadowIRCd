#!/bin/sh
# Run inside the build image with /src mounted read-only and /out writable.
set -eu
cd /src
cmake -S . -B /tmp/linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/linux --parallel
ctest --test-dir /tmp/linux --output-on-failure --no-tests=error
cmake --install /tmp/linux --strip --prefix /out/linux-x64

cmake -S . -B /tmp/windows -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake
cmake --build /tmp/windows --parallel
cmake --install /tmp/windows --strip --prefix /out/windows-x64
