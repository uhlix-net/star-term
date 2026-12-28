Name:           star-term
Version:        %{st_version}
Release:        %{st_release}%{?dist}
Summary:        SSH terminal with remote file browser, macros and RDP
License:        Apache-2.0
URL:            https://github.com/uhlix-net/star-term
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.20
BuildRequires:  gcc-c++
BuildRequires:  desktop-file-utils
BuildRequires:  pkgconfig(libssh2)
BuildRequires:  pkgconfig(libsecret-1)
BuildRequires:  pkgconfig(xcb)
BuildRequires:  openssl-devel
BuildRequires:  qt6-qtbase-devel >= 6.5

# 1.11.1-9 carries the fixes for CVE-2026-55199, -55200 and -15661.
Requires:       libssh2%{?_isa} >= 1.11.1-9
# Loaded as a plugin, so RPM cannot detect it: without it the icons are blank.
Requires:       qt6-qtsvg%{?_isa}
Requires:       dejavu-sans-mono-fonts
Requires:       hicolor-icon-theme
# RDP sessions run in xfreerdp.
Recommends:     freerdp
Recommends:     gnome-keyring

%description
Star Term is an SSH terminal written in C++ and Qt 6, with saved sessions,
a remote file browser, macros, a local shell, and Remote Desktop through
FreeRDP.

%prep
%autosetup

%build
%cmake -S windows-cpp
%cmake_build

%install
%cmake_install
mv %{buildroot}%{_bindir}/star_term %{buildroot}%{_bindir}/star-term
install -Dpm0644 linux/star-term.desktop %{buildroot}%{_datadir}/applications/star-term.desktop
install -Dpm0644 windows-cpp/assets/star-term-icon-512.png \
    %{buildroot}%{_datadir}/icons/hicolor/512x512/apps/star-term.png

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/star-term.desktop

%files
%license LICENSE
%{_bindir}/star-term
%{_datadir}/applications/star-term.desktop
%{_datadir}/icons/hicolor/512x512/apps/star-term.png

%changelog
* Mon Dec 28 2026 Hank Uhl - 0.8.3-1
- Release 0.8.3

* Sun Dec 27 2026 Hank Uhl - 0.8.3~rc1-0.1
- Fix the side panel sticking wide during file transfers
- Show the FreeRDP error when a Remote Desktop session fails
- Retry Remote Desktop with NTLM when Kerberos refuses the server name
- Show Remote Desktop sessions inside their tab

* Sat Dec 26 2026 Hank Uhl - 0.8.2-1
- Release 0.8.2

* Sat Dec 26 2026 Hank Uhl - 0.8.2~rc4-0.1
- Move the Theme list to the General tab

* Sat Dec 26 2026 Hank Uhl - 0.8.2~rc3-0.1
- Light theme terminal uses the Campbell colors

* Sat Dec 26 2026 Hank Uhl - 0.8.2~rc2-0.1
- Blank the window when a new interactive session starts

* Sat Dec 26 2026 Hank Uhl - 0.8.2~rc1-0.1
- Themed icons, softer Light theme, terminal redraw fixes

* Fri Dec 25 2026 Hank Uhl - 0.8.1-0.1
- First Linux package, for EL 9 and EL 10
