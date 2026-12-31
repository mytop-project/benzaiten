# SPDX-License-Identifier: GPL-3.0-or-later
%global build_release_value %{?build_release}%{!?build_release:1}

Name:           onii-benzaiten
Version:        0.1.0
Release:        0.%{build_release_value}%{?dist}
Summary:        Benzaiten, the Onii Rainbow web browser
License:        GPL-3.0-or-later
URL:            https://github.com/mytop-project/benzaiten
Source0:        benzaiten-%{version}.tar.gz

BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  meson
BuildRequires:  ninja-build
BuildRequires:  pkgconfig(wpe-webkit-2.0)
BuildRequires:  pkgconfig(wpe-platform-2.0)
BuildRequires:  pkgconfig(wpe-platform-headless-2.0)
BuildRequires:  pkgconfig(gio-2.0)
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel

Requires:       kf6-kirigami
Requires:       qt6-qtdeclarative
Requires:       %{name}-engine-webkit%{?_isa} = %{version}-%{release}

%description
Benzaiten is one browser for Lavender, Lilac and OniiDroid. Engines are
separate modules behind the Rainbow Engine Interface; this package holds
the Linux shell.

%package engine-webkit
Summary:        WebKit engine core for Benzaiten (WPE WebKit)
License:        GPL-3.0-or-later

%description engine-webkit
The WebKit engine module for Benzaiten, built on WPE WebKit.

%package devel
Summary:        Rainbow Engine Interface header for Benzaiten engine modules
BuildArch:      noarch

%description devel
The C header of the Rainbow Engine Interface (REI), for building engine
modules.

%prep
%autosetup -n benzaiten-%{version}

%build
%meson
%meson_build

%install
%meson_install

%files
%license LICENSE
%doc README.md
%{_bindir}/benzaiten
%{_datadir}/applications/com.oniimediaworks.benzaiten.desktop

%files engine-webkit
%license LICENSE
%dir %{_libdir}/benzaiten
%dir %{_libdir}/benzaiten/engines
%{_libdir}/benzaiten/engines/libbenzaiten-engine-webkit-wpe.so
%{_libdir}/benzaiten/engines/webkit-wpe.rei-module

%files devel
%license LICENSE
%{_includedir}/rei/rei.h

%changelog
* Thu Dec 31 2026 Onii Mediaworks <noreply@oniimediaworks.com> - 0.1.0-0
- First build: REI 0.1, shell core, WebKit core, Linux shell.
