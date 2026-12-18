#!/bin/sh
# [TEMP] Native macOS fixture; uses built audio objects without initializing audio.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
build=${1:?pass an existing macos-x64 build directory}
output=${2:?pass an isolated fixture output directory}
mkdir -p "$output"
c++ -arch x86_64 -std=gnu++14 -DDEDICATED=0 \
    -include "$root/Code/BF2/Core/BuildConfig.h" \
    -include "$root/Code/BF2/Core/PlatformCompat.h" \
    "$root/Code/Tests/audio_culling_delay_runtime.cpp" \
    -Wl,-force_load,"$build/libbf2_bf2audio_static.a" "$build/libbf2_vorbis_static.a" \
    "$build/libbf2_plugin_kit_static.a" -framework CoreAudio -framework CoreFoundation \
    -o "$output/check"
"$output/check"
