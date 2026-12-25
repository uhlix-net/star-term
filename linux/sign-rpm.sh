#!/usr/bin/env bash
# Sign the built RPMs with your release key and write checksums.
# Usage: linux/sign-rpm.sh <gpg key id>     (needs rpm-sign)
set -euo pipefail
key=${1:?usage: sign-rpm.sh <gpg key id>}
cd "$(dirname "$0")/dist"
rpmsign --define "_gpg_name $key" --addsign ./*.rpm
gpg --armor --export "$key" > RPM-GPG-KEY-star-term
sha256sum ./*.rpm > SHA256SUMS
