# SPDX-License-Identifier: GPL-3.0-or-later
# The browser itself: Linux shell, shell core library and headers. Engines
# are separate packages with their own versions (spec 0.6 section 3); see
# onii-benzaiten-engine-blink.spec.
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
BuildRequires:  pkgconfig(glib-2.0)
BuildRequires:  pkgconfig(gio-2.0)
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel

Requires:       kf6-kirigami
Requires:       qt6-qtdeclarative
Requires:       %{name}-libs%{?_isa} = %{version}-%{release}
# REI versions this shell hosts, one Provides line each. An engine package
# requires a host in its own REI range, so a shell and an engine install
# together only when they speak a common REI version.
Provides:       benzaiten-rei-host = 0.1
# Engines are optional and installed separately. dnf installs a recommended
# engine by default; it can be skipped or removed without removing the
# browser, which then shows its "no engine installed" page.
Recommends:     onii-benzaiten-engine-blink

%description
Benzaiten is one browser for Lavender, Lilac and Android. Engines are
separate modules behind the Rainbow Engine Interface (REI), packaged and
updated on their own; this package holds the Linux shell.

%package libs
Summary:        Benzaiten shell core library
License:        GPL-3.0-or-later

%description libs
The engine-neutral shell core shared by Benzaiten's shells: navigation
policy, address and search input, and the engine module loader.

%package devel
Summary:        Headers for Benzaiten engine modules and the shell core
Requires:       %{name}-libs%{?_isa} = %{version}-%{release}

%description devel
The C headers of the Rainbow Engine Interface (REI) and libbenzaiten-core.

%prep
%autosetup -n benzaiten-%{version}

%build
%meson -Dblink_engine=disabled -Dwebkit_engine=disabled
%meson_build

%install
%meson_install
mkdir -p %{buildroot}%{_libdir}/benzaiten/engines

%files
%license LICENSE
%doc README.md
%{_bindir}/benzaiten
%{_datadir}/applications/com.oniimediaworks.benzaiten.desktop

%files libs
%license LICENSE
%{_libdir}/libbenzaiten-core.so.0*
# The module loader looks here; engine packages install into it.
%dir %{_libdir}/benzaiten
%dir %{_libdir}/benzaiten/engines

%files devel
%license LICENSE
%{_includedir}/rei/rei.h
%{_includedir}/benzaiten/core.h
%{_libdir}/libbenzaiten-core.so

%changelog
* Thu Dec 31 2026 Onii Mediaworks <noreply@oniimediaworks.com> - 0.1.0-0
- Engines move to their own packages; the shell recommends the Blink engine.
- First build: REI 0.1, shell core, Linux shell.
