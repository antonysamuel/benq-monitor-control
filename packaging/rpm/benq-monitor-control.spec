%global debug_package %{nil}

Name:           benq-monitor-control
Version:        0.6.0
Release:        1%{?dist}
Summary:        Native DDC/CI controls for BenQ monitors
License:        MIT
URL:            https://github.com/antonysamuel/benq-monitor-control
Source0:        %{name}-%{version}.tar.gz
BuildRequires:  gcc-c++
BuildRequires:  make
BuildRequires:  qt6-qtbase-devel
Requires:       ddcutil

%description
BenQ Monitor Control is a Qt 6 desktop application for reading and changing
supported monitor settings through DDC/CI and ddcutil.

%prep
%autosetup -n %{name}-%{version}

%build
if command -v qmake6 >/dev/null 2>&1; then
    qmake6 benq-monitor-control.pro
else
    qmake-qt6 benq-monitor-control.pro
fi
make %{?_smp_mflags}

%install
install -Dm755 benq-monitor-control %{buildroot}%{_bindir}/benq-monitor-control
ln -s benq-monitor-control %{buildroot}%{_bindir}/ew270q-control
install -Dm644 data/benq-monitor-control.desktop \
    %{buildroot}%{_datadir}/applications/benq-monitor-control.desktop

%files
%license LICENSE
%{_bindir}/benq-monitor-control
%{_bindir}/ew270q-control
%{_datadir}/applications/benq-monitor-control.desktop