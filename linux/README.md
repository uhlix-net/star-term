# Star Term for Linux (RHEL, Rocky, AlmaLinux 9 and 10)

## Install

Qt 6 (EL 9) and libssh2 come from EPEL:

Rocky and AlmaLinux:

    sudo dnf install epel-release
    sudo dnf install ./star-term-*.el10.x86_64.rpm

RHEL (use `9` in place of `10` on RHEL 9; cloud images may name the
CodeReady Builder repository differently):

    sudo subscription-manager repos --enable codeready-builder-for-rhel-10-$(arch)-rpms
    sudo dnf install https://dl.fedoraproject.org/pub/epel/epel-release-latest-10.noarch.rpm
    sudo dnf install ./star-term-*.el10.x86_64.rpm

## Differences from the Windows version

| Feature | Linux |
|---|---|
| RDP | FreeRDP (`xfreerdp`) inside the session tab, so the app runs through Xwayland on Wayland; no remote stats in the status bar |
| WSL sessions | Replaced by File > New Local Shell |
| Saved key passphrases | Desktop keyring (Secret Service) |
| Updates | The app opens the release page; install the new RPM with `dnf` |

Settings and sessions are in `~/.local/share/uhlix.net/star_term/`.

## Build

    linux/build-rpm.sh          # EL 9 and 10, output in linux/dist/
    linux/sign-rpm.sh <key id>  # sign and write checksums

Publish the RPMs on a release that also has the Windows installer: the Windows
updater reads the latest release.
