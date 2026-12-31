# SPDX-License-Identifier: GPL-3.0-or-later
# Blink engine module for Benzaiten, packaged on its own (spec 0.6
# section 3): it carries the CEF version as its own version, its own
# manifest, and installs, updates and removes without touching the browser.
%global build_release_value %{?build_release}%{!?build_release:1}
# Browser source release the module is built from.
%global source_version 0.1.0
# REI range of this module; must match blink-cef.rei-module.in.
%global rei_min 0.1
%global rei_next_major 0.2
# Pass --define "cef_tarball <name>" and --define "cef_version <version>"
# (packaging/fetch-cef.py). The package version is CEF's release number,
# without its build and Chromium suffixes.
%global engine_version %(echo '%{cef_version}' | sed 's/+.*//')
# CEF ships prebuilt binaries; there is nothing useful to split into debuginfo.
%global debug_package %{nil}
# The engine's private CEF copy provides and needs nothing system-wide.
%global __provides_exclude_from ^%{_libdir}/benzaiten/engines/.*$
%global __requires_exclude ^lib(cef|EGL|GLESv2|vk_swiftshader|vulkan)\\.so.*$

Name:           onii-benzaiten-engine-blink
Version:        %{engine_version}
Release:        0.%{build_release_value}%{?dist}
Summary:        Blink engine for Benzaiten (Chromium Embedded Framework)
License:        GPL-3.0-or-later AND BSD-3-Clause
URL:            https://github.com/mytop-project/benzaiten
Source0:        benzaiten-%{source_version}.tar.gz
Source1:        %{cef_tarball}

BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  meson
BuildRequires:  ninja-build
BuildRequires:  cmake
BuildRequires:  pkgconfig(glib-2.0)
BuildRequires:  pkgconfig(gio-2.0)

# Any Benzaiten shell that hosts a REI version in this module's range.
Requires:       (benzaiten-rei-host >= %{rei_min} with benzaiten-rei-host < %{rei_next_major})
Provides:       benzaiten-engine(blink-cef) = %{version}

%description
The Blink engine module for Benzaiten, built on CEF %{cef_version} with
off-screen rendering. Carries its own copy of the CEF runtime. Benzaiten
works without it and shows its "no engine installed" page.

%prep
%autosetup -n benzaiten-%{source_version}
# CEF goes beside the source tree: meson refuses dependencies inside it.
rm -rf ../cef && mkdir -p ../cef
tar -xaf %{SOURCE1} -C ../cef --strip-components=1
cp ../cef/LICENSE.txt CEF-LICENSE.txt

%build
cefdir="$(realpath ../cef)"
cmake -S "$cefdir" -B "$cefdir/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$cefdir/build" --target libcef_dll_wrapper -j %{?_smp_build_ncpus}%{!?_smp_build_ncpus:2}
cp -a "$cefdir/Resources/." "$cefdir/Release/"
%meson -Dblink_engine=enabled -Dcef_root="$cefdir" -Dcef_version=%{cef_version} \
  -Dwebkit_engine=disabled -Dlinux_shell=false
%meson_build

%install
%meson_install
# The shell core and headers belong to onii-benzaiten-libs and -devel.
rm -rf %{buildroot}%{_includedir} %{buildroot}%{_libdir}/libbenzaiten-core.so*
grep -Fx "engine_version = %{cef_version}" %{buildroot}%{_libdir}/benzaiten/engines/blink-cef.rei-module
grep -Fx "rei_min = %{rei_min}" %{buildroot}%{_libdir}/benzaiten/engines/blink-cef.rei-module
rt=%{buildroot}%{_libdir}/benzaiten/engines/blink-cef
mkdir -p "$rt"
cp -a ../cef/Release/. "$rt"/
# The setuid sandbox helper is not installed setuid; Chromium uses the
# user-namespace sandbox, which Fedora allows.
rm -f "$rt"/chrome-sandbox "$rt"/*.a

%files
%license LICENSE
%license CEF-LICENSE.txt
%dir %{_libdir}/benzaiten
%dir %{_libdir}/benzaiten/engines
%{_libdir}/benzaiten/engines/libbenzaiten-engine-blink-cef.so
%{_libdir}/benzaiten/engines/benzaiten-cef-helper
%{_libdir}/benzaiten/engines/blink-cef.rei-module
%{_libdir}/benzaiten/engines/blink-cef/

%changelog
* Thu Dec 31 2026 Onii Mediaworks <noreply@oniimediaworks.com> - 150.0.26-0
- Packaged on its own, versioned by CEF; requires a shell in its REI range.
