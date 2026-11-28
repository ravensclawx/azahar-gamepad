#!/bin/bash -ex
# x264 with the Wii U GamePad decoder's patch (dist/wiiu_gamepad/x264/gamepad-drh-mode.patch), static, for
# ENABLE_WIIU_GAMEPAD: built from source into $X264_PREFIX and found through pkg-config. (The MSVC build gets the same
# patch through vcpkg: dist/wiiu_gamepad/x264 is an overlay port.)
#   X264_PREFIX  where to install (default: $PWD/build-x264)
#   X264_HOST    configure's --host when cross-compiling (x86_64-apple-darwin, x86_64-w64-mingw32)
#   X264_CROSS   configure's --cross-prefix (MXE: x86_64-w64-mingw32.shared-)
#   X264_CFLAGS  extra compiler flags (macOS: -arch x86_64 -mmacosx-version-min=13.4)
# Then: export PKG_CONFIG_PATH="$X264_PREFIX/lib/pkgconfig:$PKG_CONFIG_PATH"

X264_COMMIT=b35605ace3ddf7c1a5d67a2eb553f034aef41d55
X264_PREFIX="${X264_PREFIX:-$PWD/build-x264}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$(mktemp -d)"

# nasm for x264's x86 code (not needed on ARM); built from source when the system has none
if [[ "$X264_HOST" == x86_64* || ( -z "$X264_HOST" && "$(uname -m)" == x86_64 ) ]] && ! command -v nasm > /dev/null; then
    (cd "$WORK" && curl -sSfL https://www.nasm.us/pub/nasm/releasebuilds/2.16.03/nasm-2.16.03.tar.xz | tar xJ &&
     cd nasm-2.16.03 && ./configure --prefix="$X264_PREFIX" > /dev/null && make -j"$(getconf _NPROCESSORS_ONLN)" > /dev/null &&
     make install > /dev/null)
    export PATH="$X264_PREFIX/bin:$PATH"
fi

cd "$WORK"
git init -q x264 && cd x264
git fetch -q --depth 1 https://code.videolan.org/videolan/x264.git "$X264_COMMIT"
git checkout -q FETCH_HEAD
git apply "$ROOT/dist/wiiu_gamepad/x264/gamepad-drh-mode.patch"
CFLAGS="$X264_CFLAGS" LDFLAGS="$X264_CFLAGS" ./configure --prefix="$X264_PREFIX" --enable-static --disable-cli \
    --disable-opencl --enable-pic --bit-depth=8 ${X264_HOST:+--host=$X264_HOST} ${X264_CROSS:+--cross-prefix=$X264_CROSS}
make -j"$(getconf _NPROCESSORS_ONLN)"
make install
rm -rf "$WORK"
