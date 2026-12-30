#!/bin/bash
# build.sh mac|linux|windows <new build folder>: the recorder for one system, as one file in ../programs. Nothing is fetched.
#   mac       on a Mac with Xcode's command line tools: for Apple and Intel processors in one file, macOS 10.15 and newer
#   linux     on x86-64 Linux with g++ and the static C library: needs nothing of the system it runs on
#   windows   anywhere with MinGW-w64 (x86_64-w64-mingw32-g++): one file, 64-bit
# All need cmake and ninja.
set -euo pipefail
h=$(cd "$(dirname "$0")" && pwd)
[ $# = 2 ] && [ ! -e "$2" ] || { echo "usage: build.sh mac|linux|windows <new build folder>" >&2; exit 1; }
mkdir -p "$2" "$h/../programs"; b=$(cd "$2" && pwd); to=$h/../programs
make() { cmake -G Ninja -S "$h" -B "$b/$1" -DCMAKE_BUILD_TYPE=Release "${@:2}" > "$b/$1.log" 2>&1 && ninja -C "$b/$1" dsclip-record >> "$b/$1.log" 2>&1 || { tail -25 "$b/$1.log" >&2; echo "build: $1 failed, log $b/$1.log" >&2; exit 1; }; }
case $1 in
    mac) for a in arm64 x86_64; do make $a -DCMAKE_OSX_ARCHITECTURES=$a -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15; strip "$b/$a/dsclip-record"; done
         lipo -create "$b/arm64/dsclip-record" "$b/x86_64/dsclip-record" -output "$to/dsclip-record-mac"; codesign --force --sign - "$to/dsclip-record-mac"; f=dsclip-record-mac;;
    linux) make linux; f=dsclip-record-linux; cp "$b/linux/dsclip-record" "$to/$f"; strip "$to/$f";;
    windows) make windows -DCMAKE_TOOLCHAIN_FILE="$h/mingw.cmake"; f=dsclip-record.exe; cp "$b/windows/dsclip-record.exe" "$to/$f"; x86_64-w64-mingw32-strip "$to/$f";;
    *) echo "build: mac, linux or windows" >&2; exit 1;;
esac
ls -l "$to/$f"
