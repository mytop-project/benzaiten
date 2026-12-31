# SPDX-License-Identifier: GPL-3.0-or-later
%global build_release_value %{?build_release}%{!?build_release:1}
# CEF ships prebuilt binaries; there is nothing useful to split into debuginfo.
%global debug_package %{nil}
# The engine's private CEF copy provides and needs nothing system-wide.
%global __provides_exclude_from ^%{_libdir}/benzaiten/engines/.*$
%global __requires_exclude ^lib(cef|EGL|GLESv2|vk_swiftshader|vulkan)\\.so.*$

Name:           onii-benzaiten
Version:        0.1.0
Release:        0.%{build_release_value}%{?dist}
Summary:        Benzaiten, the Onii Rainbow web browser
License:        GPL-3.0-or-later
URL:            https://github.com/mytop-project/benzaiten
Source0:        benzaiten-%{version}.tar.gz
# CEF minimal binary distribution, fetched and checksum-verified by CI
# (packaging/fetch-cef.py). Pass --define "cef_tarball <name>" and
# --define "cef_version <version>".
Source1:        %{cef_tarball}

BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  meson
BuildRequires:  ninja-build
BuildRequires:  cmake
BuildRequires:  pkgconfig(glib-2.0)
BuildRequires:  pkgconfig(gio-2.0)
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel

Requires:       kf6-kirigami
Requires:       qt6-qtdeclarative
Requires:       %{name}-libs%{?_isa} = %{version}-%{release}
Requires:       %{name}-engine-blink%{?_isa} = %{version}-%{release}

%description
Benzaiten is one browser for Lavender, Lilac and Android. Engines are
separate modules behind the Rainbow Engine Interface; this package holds
the Linux shell.

%package libs
Summary:        Benzaiten shell core library
License:        GPL-3.0-or-later

%description libs
The engine-neutral shell core shared by Benzaiten's shells: navigation
policy, address and search input, and the engine module loader.

%package engine-blink
Summary:        Blink engine core for Benzaiten (Chromium Embedded Framework)
License:        GPL-3.0-or-later AND BSD-3-Clause

%description engine-blink
The Blink engine module for Benzaiten, built on CEF %{cef_version} with
off-screen rendering. Carries its own copy of the CEF runtime.

%package devel
Summary:        Headers for Benzaiten engine modules and the shell core
Requires:       %{name}-libs%{?_isa} = %{version}-%{release}

%description devel
The C headers of the Rainbow Engine Interface (REI) and libbenzaiten-core.

%prep
%autosetup -n benzaiten-%{version}
# CEF goes beside the source tree: meson refuses dependencies inside it.
rm -rf ../cef && mkdir -p ../cef
tar -xaf %{SOURCE1} -C ../cef --strip-components=1
cp ../cef/LICENSE.txt CEF-LICENSE.txt

%build
cefdir="$(realpath ../cef)"
cmake -S "$cefdir" -B "$cefdir/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$cefdir/build" --target libcef_dll_wrapper -j %{?_smp_build_ncpus}%{!?_smp_build_ncpus:2}
cp -a "$cefdir/Resources/." "$cefdir/Release/"
%meson -Dblink_engine=enabled -Dcef_root="$cefdir" -Dcef_version=%{cef_version}
%meson_build

%install
%meson_install
rt=%{buildroot}%{_libdir}/benzaiten/engines/blink-cef
mkdir -p "$rt"
cp -a ../cef/Release/. "$rt"/
# The setuid sandbox helper is not installed setuid; Chromium uses the
# user-namespace sandbox, which Fedora allows.
rm -f "$rt"/chrome-sandbox "$rt"/*.a

%files
%license LICENSE
%doc README.md
%{_bindir}/benzaiten
%{_datadir}/applications/com.oniimediaworks.benzaiten.desktop

%files libs
%license LICENSE
%{_libdir}/libbenzaiten-core.so.0*

%files engine-blink
%license LICENSE
%license CEF-LICENSE.txt
%dir %{_libdir}/benzaiten
%dir %{_libdir}/benzaiten/engines
%{_libdir}/benzaiten/engines/libbenzaiten-engine-blink-cef.so
%{_libdir}/benzaiten/engines/benzaiten-cef-helper
%{_libdir}/benzaiten/engines/blink-cef.rei-module
%{_libdir}/benzaiten/engines/blink-cef/

%files devel
%license LICENSE
%{_includedir}/rei/rei.h
%{_includedir}/benzaiten/core.h
%{_libdir}/libbenzaiten-core.so

%changelog
* Thu Dec 31 2026 Onii Mediaworks <noreply@oniimediaworks.com> - 0.1.0-0
- First build: REI 0.1, shell core, Blink core through CEF, Linux shell.
