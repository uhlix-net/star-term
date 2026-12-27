#!/usr/bin/env bash
# Build the Star Term RPMs in clean AlmaLinux containers (needs podman).
# Usage: linux/build-rpm.sh [EL version ...]     default: 9 10
# Builds the working tree, including uncommitted changes to tracked and new files.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
version=$(sed -n 's/^project(star_term VERSION \([0-9.]*\)).*/\1/p' "$root/windows-cpp/CMakeLists.txt")
# "0.8.2rc1" is packaged as 0.8.2~rc1, which RPM sorts before 0.8.2.
suffix=$(sed -n 's/^set(STAR_TERM_VERSION "${PROJECT_VERSION}\([^"]*\)").*/\1/p' "$root/windows-cpp/CMakeLists.txt")
version="$version${suffix:+~$suffix}"
release=${ST_RELEASE:-0.1}
out="$root/linux/dist"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

mkdir -p "$out"
# A throwaway index captures the working tree without touching the real one.
export GIT_INDEX_FILE="$work/index"
git -C "$root" read-tree HEAD
git -C "$root" add -A
tree=$(git -C "$root" write-tree)
unset GIT_INDEX_FILE
git -C "$root" archive --prefix="star-term-$version/" -o "$work/star-term-$version.tar.gz" "$tree" \
    LICENSE linux windows-cpp/CMakeLists.txt windows-cpp/resources.qrc \
    windows-cpp/src windows-cpp/assets
cp "$root/linux/star-term.spec" "$work/star-term.spec"

[ $# -gt 0 ] || set -- 9 10
for el in "$@"; do
    echo "=== EL$el ==="
    podman run --rm --security-opt label=disable \
        -v "$work":/src:ro -v "$out":/out \
        "docker.io/library/almalinux:$el" bash -euc "
            dnf -yq install epel-release dnf-plugins-core rpm-build
            dnf config-manager --set-enabled crb
            defs=(--define 'st_version $version' --define 'st_release $release')
            dnf -yq builddep \"\${defs[@]}\" /src/star-term.spec
            mkdir -p /root/rpmbuild/SOURCES
            cp /src/star-term-$version.tar.gz /root/rpmbuild/SOURCES/
            rpmbuild -ba \"\${defs[@]}\" /src/star-term.spec
            cp /root/rpmbuild/RPMS/*/star-term-$version-*.rpm /root/rpmbuild/SRPMS/*.rpm /out/
        "
done
ls -l "$out"
