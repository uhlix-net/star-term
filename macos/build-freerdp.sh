#!/usr/bin/env bash
# Builds the static FreeRDP client libraries Star Term links for Remote Desktop.
# Needs CMake, Ninja and pkg-config.
# Usage: build-freerdp.sh <output directory> <vcpkg installed triplet directory>
# To pick up FreeRDP security fixes, raise VERSION and SHA256 and rebuild.
set -euo pipefail
VERSION=3.35.1
SHA256=c9d237918f6ddb0823710ecb9e1e4ff3a4ccf6d0125a444dbf4dac7f0f20fbdb

here=$(cd "$(dirname "$0")" && pwd)
out=${1:?output directory}
export MACOSX_DEPLOYMENT_TARGET=12.0
src=$out/freerdp-$VERSION
deps=${2:?vcpkg installed triplet directory}
mkdir -p "$out"

if [ ! -d "$src" ]; then
    curl -fsSL -o "$out/freerdp.tar.gz" \
        "https://github.com/FreeRDP/FreeRDP/releases/download/$VERSION/freerdp-$VERSION.tar.gz"
    echo "$SHA256  $out/freerdp.tar.gz" | shasum -a 256 -c -
    tar xzf "$out/freerdp.tar.gz" -C "$out"
fi

off=(WITH_SERVER WITH_SAMPLE WITH_PROXY WITH_SHADOW WITH_PLATFORM_SERVER
     WITH_CLIENT_SDL WITH_CLIENT_MAC WITH_X11 WITH_WAYLAND WITH_FFMPEG
     WITH_SWSCALE WITH_DSP_FFMPEG WITH_CAIRO WITH_KRB5 WITH_PKCS11 WITH_FUSE
     WITH_JPEG WITH_OPENH264 WITH_OPUS WITH_FAAD2 WITH_FAAC WITH_SOXR
     WITH_AAD WITH_WEBVIEW CHANNEL_URBDRC WITH_MANPAGES WITH_WINPR_TOOLS
     WITH_CLIENT_INTERFACE BUILD_TESTING BUILD_SHARED_LIBS)
flags=()
for option in "${off[@]}"; do flags+=("-D$option=OFF"); done

cmake -S "$src" -B "$out/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
    -DCMAKE_INSTALL_PREFIX="$out/prefix" \
    -DCMAKE_PREFIX_PATH="$deps" -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF \
    -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
    -DOPENSSL_ROOT_DIR="$deps" -DOPENSSL_USE_STATIC_LIBS=ON \
    -DWITH_CLIENT=ON -DWITH_CLIENT_COMMON=ON -DWITH_UNICODE_BUILTIN=ON "${flags[@]}"
cmake --build "$out/build"
cmake --install "$out/build" >/dev/null

# License texts for everything linked into the app.
mkdir -p "$out/licenses"
cp "$src/LICENSE" "$out/licenses/FreeRDP.txt"
for f in "$deps"/share/*/copyright; do
    name=$(basename "$(dirname "$f")")
    case $name in vcpkg-*) ;; *) cp "$f" "$out/licenses/$name.txt" ;; esac
done
