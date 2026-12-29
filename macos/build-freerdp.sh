#!/usr/bin/env bash
# Builds the sdl-freerdp that ships inside Star Term.app: one program, with
# FreeRDP and its libraries linked statically. Needs CMake, Ninja, pkg-config
# and vcpkg (VCPKG_ROOT). Usage: build-freerdp.sh <output directory>
# To pick up FreeRDP security fixes, raise VERSION and SHA256 and rebuild.
set -euo pipefail
VERSION=3.35.1
SHA256=c9d237918f6ddb0823710ecb9e1e4ff3a4ccf6d0125a444dbf4dac7f0f20fbdb

here=$(cd "$(dirname "$0")" && pwd)
out=${1:?output directory}
: "${VCPKG_ROOT:?set VCPKG_ROOT}"
export MACOSX_DEPLOYMENT_TARGET=12.0
src=$out/freerdp-$VERSION
deps=$out/vcpkg_installed
mkdir -p "$out"

if [ ! -d "$src" ]; then
    curl -fsSL -o "$out/freerdp.tar.gz" \
        "https://github.com/FreeRDP/FreeRDP/releases/download/$VERSION/freerdp-$VERSION.tar.gz"
    echo "$SHA256  $out/freerdp.tar.gz" | shasum -a 256 -c -
    tar xzf "$out/freerdp.tar.gz" -C "$out"
fi

"$VCPKG_ROOT/vcpkg" install --triplet arm64-osx --overlay-triplets="$here/triplets" \
    --x-manifest-root="$here/freerdp" --x-install-root="$deps"

off=(WITH_SERVER WITH_SAMPLE WITH_PROXY WITH_SHADOW WITH_PLATFORM_SERVER
     WITH_CLIENT_MAC WITH_CLIENT_SDL2 WITH_X11 WITH_WAYLAND WITH_FFMPEG
     WITH_SWSCALE WITH_DSP_FFMPEG WITH_CAIRO WITH_KRB5 WITH_PKCS11 WITH_FUSE
     WITH_JPEG WITH_OPENH264 WITH_OPUS WITH_FAAD2 WITH_FAAC WITH_SOXR
     WITH_AAD WITH_WEBVIEW CHANNEL_URBDRC WITH_MANPAGES WITH_WINPR_TOOLS
     WITH_SDL_IMAGE_DIALOGS BUILD_TESTING BUILD_SHARED_LIBS)
flags=()
for option in "${off[@]}"; do flags+=("-D$option=OFF"); done

cmake -S "$src" -B "$out/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
    -DCMAKE_PREFIX_PATH="$deps/arm64-osx" -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF \
    -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
    -DOPENSSL_ROOT_DIR="$deps/arm64-osx" -DOPENSSL_USE_STATIC_LIBS=ON \
    -DWITH_CLIENT=ON -DWITH_CLIENT_SDL=ON -DWITH_CLIENT_SDL3=ON \
    -DWITH_SDL_LINK_SHARED=OFF -DWITH_UNICODE_BUILTIN=ON "${flags[@]}"
cmake --build "$out/build"

binary=$(find "$out/build" -type f -perm +111 \( -name sdl-freerdp -o -name sdl3-freerdp \) | head -1)
[ -n "$binary" ] || { echo "sdl-freerdp was not built" >&2; exit 1; }
cp "$binary" "$out/sdl-freerdp"

# License texts for everything linked into it.
mkdir -p "$out/licenses"
cp "$src/LICENSE" "$out/licenses/FreeRDP.txt"
for f in "$deps"/arm64-osx/share/*/copyright; do
    name=$(basename "$(dirname "$f")")
    case $name in vcpkg-*) ;; *) cp "$f" "$out/licenses/$name.txt" ;; esac
done
