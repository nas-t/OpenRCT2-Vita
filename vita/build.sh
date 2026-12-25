#!/bin/sh
# Builds eboot.bin into ../../build. Needs VITASDK with the packages sdl2 libzip
# zstd freetype flac libogg libvorbis speexdsp libpng zlib vitaGL vitaShaRK
# libmathneon SceShaccCgExt taihen, and JSON_DIR with nlohmann/json.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
export VITASDK=${VITASDK:-$root/toolchain/vitasdk}
JSON_DIR=${JSON_DIR:-$root/toolchain/json/single_include}
export PATH="$VITASDK/bin:$PATH"
build=${BUILD_DIR:-$root/build}
cmake -S "$here" -B "$build" -G "Unix Makefiles" -DJSON_INCLUDE_DIR="$JSON_DIR" "$@"
cmake --build "$build" -j "${JOBS:-18}" -- ${MAKE_ARGS:-}
