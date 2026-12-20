#!/bin/bash
# The macOS client's libraries, built once into <prefix> and cached by the workflow (key: this file's hash).
#
#   build_deps_mac.sh <prefix>
#
# SDL3, SDL3_image (ImageIO: no libpng of its own) and SDL3_mixer (libxmp and stb_vorbis built in), as dylibs with @rpath ids;
# libpng and FreeType static for the game; the Khronos GLES 3 headers; ANGLE (libEGL.dylib, libGLESv2.dylib) from a pinned Electron release,
# because ANGLE has no release builds and its own build needs depot_tools and far more runner time. Chromium itself links ANGLE into
# its framework since about version 143 (snapshot 1745037 has no such dylibs); Electron still ships them. ANGLE is BSD licensed
# (LICENSE-ANGLE.txt), Electron MIT. pkg-config files for the system's libxml2, libcurl and zlib, from the SDK.
# macOS 11 and newer; arm64, or Intel with ARCH=x86_64 (on an Apple silicon Mac too: Rosetta runs configure's test programs).
set -e
D=${1:?prefix}
J=${JOBS:-4}
export MACOSX_DEPLOYMENT_TARGET=11.0
ARCH=${ARCH:-arm64}
SDL3_TAG=release-3.4.18; SDL3_IMAGE_TAG=release-3.4.8; SDL3_MIXER_TAG=release-3.2.4
# the commits of those tags: a clone that is not at its commit stops the build
SDL3_COMMIT=829a65d769d935c4852f8159e964312c0957260a; SDL3_IMAGE_COMMIT=0891fc30428b518e7d018677bd6fa95c1a50f4c6
SDL3_MIXER_COMMIT=72a81869b45e249e8e67102db4e98dd2441f05a1
PNG_VER=1.6.59; PNG_SUM=d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389
# FreeType: the same version and options as the Windows and Linux clients (desktop/release/deps.sh)
FT_VER=2.15.0; FT_SUM=93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5
FT_CONFIGURE="--enable-static --disable-shared --without-zlib --without-bzip2 --without-png --without-harfbuzz --without-brotli"
# Electron, for its ANGLE: the sums are the ones of the release's SHASUMS256.txt
ELECTRON_VER=v42.0.0
if [ "$ARCH" = x86_64 ]; then
  ELECTRON_ARCH=x64; ELECTRON_SUM=49f6e7ebd60f84b687af933eda5e87dce9525e1139151ff4cfd53821d3285358
else
  ELECTRON_ARCH=arm64; ELECTRON_SUM=3c619bb8ec6a243142e392335382a3383739a9977ca85067cb1f31599ff993e5
fi
# the Khronos headers and ANGLE's licence, each from one commit
GL_REGISTRY_COMMIT=6af574a14089ccfee87efe230ebcdd8742859813; EGL_REGISTRY_COMMIT=8e56e86e65687697ef54114cdb1afabdfac756bf
ANGLE_COMMIT=88f14a0339754507f92ea4da42a1473afd7683a4
SDK=$(xcrun --show-sdk-path)
mkdir -p "$D/include" "$D/lib/pkgconfig" "$D/angle"
W=$(mktemp -d)
cd "$W"

# check <file> <sha256>: the build stops on any other content
check() {
  echo "$2  $1" | shasum -a 256 -c - > /dev/null || { echo "wrong sha256: $1"; exit 1; }
}

cmake_sdl() { # repo tag commit folder options...
  local repo=$1 tag=$2 commit=$3 dir=$4; shift 4
  git clone -q --depth 1 --recurse-submodules --shallow-submodules --branch "$tag" "https://github.com/libsdl-org/$repo.git" "$dir"
  [ "$(git -C "$dir" rev-parse HEAD)" = "$commit" ] || { echo "$repo $tag is not at $commit"; exit 1; }
  cmake -S "$dir" -B "$dir/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$D" -DCMAKE_PREFIX_PATH="$D" \
    -DCMAKE_OSX_ARCHITECTURES=$ARCH -DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET -DCMAKE_INSTALL_NAME_DIR=@rpath "$@" > "$dir.log" 2>&1 || { tail -40 "$dir.log"; exit 1; }
  cmake --build "$dir/build" -j$J >> "$dir.log" 2>&1 || { tail -40 "$dir.log"; exit 1; }
  cmake --install "$dir/build" >> "$dir.log" 2>&1
}

if [ ! -f "$D/lib/libSDL3.dylib" ]; then
  cmake_sdl SDL $SDL3_TAG $SDL3_COMMIT sdl3 -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_STATIC=OFF -DSDL_SHARED=ON
fi
if [ ! -f "$D/lib/libSDL3_image.dylib" ]; then
  cmake_sdl SDL_image $SDL3_IMAGE_TAG $SDL3_IMAGE_COMMIT sdl3_image -DSDLIMAGE_VENDORED=OFF -DSDLIMAGE_SAMPLES=OFF -DSDLIMAGE_TESTS=OFF \
    -DSDLIMAGE_BACKEND_IMAGEIO=ON -DSDLIMAGE_AVIF=OFF -DSDLIMAGE_JXL=OFF -DSDLIMAGE_TIF=OFF -DSDLIMAGE_WEBP=OFF
fi
if [ ! -f "$D/lib/libSDL3_mixer.dylib" ]; then
  # music only (fire.xm through libxmp, plus ogg/wav), as on Linux (web/docker/sdl3.Dockerfile); built in, no more dylibs
  cmake_sdl SDL_mixer $SDL3_MIXER_TAG $SDL3_MIXER_COMMIT sdl3_mixer -DSDLMIXER_VENDORED=ON -DSDLMIXER_DEPS_SHARED=OFF -DSDLMIXER_SAMPLES=OFF -DSDLMIXER_TESTS=OFF \
    -DSDLMIXER_FLAC=OFF -DSDLMIXER_GME=OFF -DSDLMIXER_MIDI=OFF -DSDLMIXER_OPUS=OFF -DSDLMIXER_WAVPACK=OFF -DSDLMIXER_MP3=OFF \
    -DSDLMIXER_MOD=ON -DSDLMIXER_MOD_XMP=ON -DSDLMIXER_VORBIS=ON
fi
if [ ! -f "$D/lib/libfreetype.a" ]; then
  curl -fsSL --retry 3 --retry-connrefused -o ft.tar.xz "https://download.savannah.gnu.org/releases/freetype/freetype-$FT_VER.tar.xz"
  check ft.tar.xz $FT_SUM
  tar xJf ft.tar.xz && cd "freetype-$FT_VER"
  ./configure --prefix="$D" $FT_CONFIGURE CFLAGS="-O2 -arch $ARCH" > ../ft.log 2>&1 || { tail -30 ../ft.log; exit 1; }
  make -j$J >> ../ft.log 2>&1 && make install >> ../ft.log 2>&1 || { tail -30 ../ft.log; exit 1; }
  rm -f "$D"/lib/libfreetype*.dylib
  cd "$W"
fi
if [ ! -f "$D/lib/libpng16.a" ]; then
  curl -fsSL --retry 3 --retry-connrefused -o png.tar.xz "https://download.sourceforge.net/libpng/libpng-$PNG_VER.tar.xz"
  check png.tar.xz $PNG_SUM
  tar xJf png.tar.xz && cd "libpng-$PNG_VER"
  ./configure --prefix="$D" --enable-static --disable-shared --disable-arm-neon CFLAGS="-O2 -arch $ARCH" > ../png.log 2>&1 || { tail -30 ../png.log; exit 1; }
  make -j$J >> ../png.log 2>&1 && make install >> ../png.log 2>&1 || { tail -30 ../png.log; exit 1; }
  rm -f "$D"/lib/libpng*.dylib
  cd "$W"
fi

# GLES 3 headers only: rGLES2Native.h loads every entry point from the context, so nothing links against ANGLE
if [ ! -f "$D/include/GLES3/gl3.h" ]; then
  mkdir -p "$D/include/GLES2" "$D/include/GLES3" "$D/include/KHR"
  G=https://raw.githubusercontent.com/KhronosGroup/OpenGL-Registry/$GL_REGISTRY_COMMIT/api
  for f in GLES2/gl2.h:ba5e8e1755642efeb2d0f34b4cfe261cdbf6471e7763a40c7de10dff4c3c4921 \
           GLES2/gl2ext.h:9afc725e9dda7c8b476e7337e75b22fa660ed462c169e203ec28c10e62f91f4c \
           GLES2/gl2platform.h:f5da0747540a50be5f44aad264aae45bdf157a192c40f17487dd9a2f99c71b6c \
           GLES3/gl3.h:a0e4880142bd059bd4d7446f257920b5020b8bbb0a86eb0149cbd1ea2fcf8cb0 \
           GLES3/gl3platform.h:a9e060dae5a2b11c5a889b679692b7089a10a7e03ebfbb6cf28217f6e322fb08; do
    curl -fsSL -o "$D/include/${f%%:*}" "$G/${f%%:*}"
    check "$D/include/${f%%:*}" "${f##*:}"
  done
  curl -fsSL -o "$D/include/KHR/khrplatform.h" "https://raw.githubusercontent.com/KhronosGroup/EGL-Registry/$EGL_REGISTRY_COMMIT/api/KHR/khrplatform.h"
  check "$D/include/KHR/khrplatform.h" 7b1e01aaa7ad8f6fc34b5c7bdf79ebf5189bb09e2c4d2e79fc5d350623d11e83
fi

if [ ! -f "$D/angle/libGLESv2.dylib" ]; then
  curl -fsSL -o electron.zip "https://github.com/electron/electron/releases/download/$ELECTRON_VER/electron-$ELECTRON_VER-darwin-$ELECTRON_ARCH.zip"
  check electron.zip $ELECTRON_SUM
  unzip -q electron.zip 'Electron.app/Contents/Frameworks/Electron Framework.framework/Versions/A/Libraries/lib*' -d electron
  for lib in libEGL.dylib libGLESv2.dylib; do
    cp "$(find electron -name $lib | head -1)" "$D/angle/$lib"
  done
  # their own names, and each other's, relative to where they lie
  for lib in libEGL.dylib libGLESv2.dylib; do
    install_name_tool -id "@rpath/$lib" "$D/angle/$lib"
    for dep in $(otool -L "$D/angle/$lib" | tail -n +2 | awk '{print $1}' | grep -E 'lib(EGL|GLESv2)\.dylib' || true); do
      install_name_tool -change "$dep" "@loader_path/$(basename "$dep")" "$D/angle/$lib"
    done
    # arm64 runs no code with a broken signature: ad-hoc again until the bundle is signed
    codesign --force -s - "$D/angle/$lib"
  done
  curl -fsSL "https://chromium.googlesource.com/angle/angle/+/$ANGLE_COMMIT/LICENSE?format=TEXT" | base64 --decode > "$D/angle/LICENSE-ANGLE.txt"
  check "$D/angle/LICENSE-ANGLE.txt" bf4da21bd20bcfb5b60b7ecc67fa864a79be049e21d6178076887f178dd6c71a
  echo "Electron $ELECTRON_VER darwin-$ELECTRON_ARCH" > "$D/angle/SOURCE.txt"
  otool -L "$D/angle/libEGL.dylib" "$D/angle/libGLESv2.dylib"
fi

# the system's libraries, as pkg-config sees them; KHRONOS_STATIC as on Windows (rGLES2.cpp defines the gl* names)
cat > "$D/lib/pkgconfig/glesv2.pc" <<EOF
prefix=$D
includedir=\${prefix}/include

Name: glesv2
Description: GLES 3 headers only (entry points loaded at run time)
Version: 3.0
Cflags: -I\${includedir} -DKHRONOS_STATIC
Libs:
EOF
cat > "$D/lib/pkgconfig/libxml-2.0.pc" <<EOF
Name: libxml-2.0
Description: the system's libxml2
Version: 2.9.13
Cflags: -I$SDK/usr/include/libxml2
Libs: -lxml2
EOF
cat > "$D/lib/pkgconfig/libcurl.pc" <<EOF
Name: libcurl
Description: the system's libcurl
Version: 8.0.0
Cflags:
Libs: -lcurl
EOF
cat > "$D/lib/pkgconfig/zlib.pc" <<EOF
Name: zlib
Description: the system's zlib
Version: 1.2.12
Cflags:
Libs: -lz
EOF
rm -rf "$W"
ls -la "$D/lib" "$D/angle"
