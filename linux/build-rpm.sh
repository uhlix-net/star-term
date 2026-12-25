#!/usr/bin/env bash
# Build the Star Term RPMs in clean AlmaLinux containers (needs podman).
# Usage: linux/build-rpm.sh [EL version ...]     default: 9 10
# Builds the last commit (HEAD); uncommitted changes are not included.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
version=$(sed -n 's/^project(star_term VERSION \([0-9.]*\)).*/\1/p' "$root/windows-cpp/CMakeLists.txt")
release=${ST_RELEASE:-0.1}
out="$root/linux/dist"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

mkdir -p "$out"
git -C "$root" archive --prefix="star-term-$version/" -o "$work/star-term-$version.tar.gz" HEAD \
    LICENSE linux windows-cpp/CMakeLists.txt windows-cpp/resources.qrc \
    windows-cpp/src windows-cpp/assets
git -C "$root" show HEAD:linux/star-term.spec > "$work/star-term.spec"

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
