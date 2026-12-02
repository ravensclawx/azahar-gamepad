#!/bin/bash -ex

if [ "$GITHUB_REF_TYPE" == "tag" ]; then
	export EXTRA_CMAKE_FLAGS=(-DENABLE_QT_UPDATE_CHECKER=OFF)
fi

if [ "$BUILD_ARCH" == "x86_64" ]; then
    export EXTRA_CMAKE_FLAGS=("${EXTRA_CMAKE_FLAGS[@]}" -DENABLE_FFMPEG=OFF)
fi

if [ "$BUILD_ARCH" == "arm64" ]; then
    export EXTRA_CMAKE_FLAGS=("${EXTRA_CMAKE_FLAGS[@]}" -DCMAKE_TOOLCHAIN_FILE=$HOME/conan/conan_toolchain.cmake)
fi

# x264 with the Wii U GamePad's patch (ENABLE_WIIU_GAMEPAD), for this architecture
if [ "$BUILD_ARCH" == "x86_64" ] && [ "$(uname -m)" != "x86_64" ]; then
    export X264_HOST=x86_64-apple-darwin
fi
X264_PREFIX="$PWD/build-x264/$BUILD_ARCH" X264_CFLAGS="-arch $BUILD_ARCH -mmacosx-version-min=13.4" ./.ci/x264.sh
export PKG_CONFIG_PATH="$PWD/build-x264/$BUILD_ARCH/lib/pkgconfig:$PKG_CONFIG_PATH"

mkdir -p build/$BUILD_ARCH && cd build/$BUILD_ARCH
cmake ../.. -GNinja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$BUILD_ARCH" \
    -DENABLE_ROOM_STANDALONE=OFF \
    -DENABLE_DISCORD_RPC=ON \
	"${EXTRA_CMAKE_FLAGS[@]}"
ninja
ninja bundle
mv ./bundle/azahar.app ./bundle/Azahar.app # TODO: Can this be done in CMake?


CURRENT_ARCH=`arch`
if [ "$BUILD_ARCH" = "$CURRENT_ARCH" ]; then
  ctest -VV -C Release
fi
