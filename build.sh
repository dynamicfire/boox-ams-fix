#!/bin/sh
# Build the amspatch binaries (static, Android API 30+) and the module zip.
# Needs the Android NDK: set ANDROID_NDK_HOME, or have one under ~/Library/Android/sdk/ndk.
set -eu
cd "$(dirname "$0")"
NDK=${ANDROID_NDK_HOME:-$(ls -d "$HOME"/Library/Android/sdk/ndk/* 2>/dev/null | sort -V | tail -1)}
TC=$(ls -d "$NDK"/toolchains/llvm/prebuilt/* | head -1)/bin
for t in arm64-v8a:aarch64-linux-android30 armeabi-v7a:armv7a-linux-androideabi30; do
    abi=${t%%:*}; triple=${t#*:}
    mkdir -p "bin/$abi"
    "$TC/$triple-clang" -O2 -Wall -Wextra -static -s -o "bin/$abi/amspatch" src/amspatch.c
done
version=$(sed -n 's/^version=//p' module.prop)
rm -f "boox-ams-fix-$version.zip"
zip -r -X "boox-ams-fix-$version.zip" module.prop customize.sh post-fs-data.sh uninstall.sh bin
echo "built boox-ams-fix-$version.zip"
