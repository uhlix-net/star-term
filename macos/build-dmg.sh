#!/usr/bin/env bash
# Run on an Apple silicon Mac. Needs the Command Line Tools, CMake, Ninja, Qt 6
# (QT_DIR=.../6.x/macos) and vcpkg (VCPKG_ROOT). Produces
# macos/dist/Star-Term-<version>-arm64.dmg, signed ad hoc: private testing only.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../windows-cpp
build=${BUILD_DIR:-$here/build}
: "${QT_DIR:?set QT_DIR}" "${VCPKG_ROOT:?set VCPKG_ROOT}"
export MACOSX_DEPLOYMENT_TARGET=12.0

# The app's libraries first: FreeRDP is built against the same OpenSSL.
(cd "$src" && "$VCPKG_ROOT/vcpkg" install --triplet arm64-osx \
    --overlay-triplets="$here/triplets" --x-install-root="$build/vcpkg_installed")
freerdp=${FREERDP_DIR:-$build/freerdp}
"$here/build-freerdp.sh" "$freerdp" "$build/vcpkg_installed/arm64-osx"

cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QT_DIR;$freerdp/prefix" -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET \
    -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
    -DVCPKG_TARGET_TRIPLET=arm64-osx -DVCPKG_OVERLAY_TRIPLETS="$here/triplets"
cmake --build "$build"

version=$(sed -n 's/^project(star_term VERSION \([0-9.]*\).*/\1/p' "$src/CMakeLists.txt")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
app="$work/stage/Star Term.app"
mkdir -p "$work/stage" "$work/star-term.iconset" "$here/dist"
ditto "$build/Star Term.app" "$app"

for size in 16 32 128 256 512; do
    for scale in 1 2; do
        px=$((size * scale)); suffix=; [ $scale = 2 ] && suffix=@2x
        sips -z $px $px "$src/assets/star-term-icon-512.png" \
            --out "$work/star-term.iconset/icon_${size}x$size$suffix.png" >/dev/null
    done
done
mkdir -p "$app/Contents/Resources"
iconutil -c icns "$work/star-term.iconset" -o "$app/Contents/Resources/star-term.icns"

"$QT_DIR/bin/macdeployqt" "$app"

mkdir -p "$app/Contents/Resources"
ditto "$freerdp/licenses" "$app/Contents/Resources/licenses"
codesign --force --deep --sign - "$app"      # signing comes last
codesign --verify --deep --strict "$app"

ln -s /Applications "$work/stage/Applications"
dmg="$here/dist/Star-Term-$version-arm64${DMG_SUFFIX:-}.dmg"
hdiutil create -volname "Star Term" -srcfolder "$work/stage" -ov -format UDZO "$dmg" >/dev/null
hdiutil verify "$dmg" >/dev/null
echo "Built $dmg"
