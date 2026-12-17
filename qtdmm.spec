%bcond test 1
%global	toolchain gcc
# application id: desktop file, icons and AppStream component
%global	appid io.github.qtdmm.qtdmm

Name:		qtdmm
Version:	27.1
# Für RC's -p -e rcX
# Sonst -p -e weglassen
Release:	%autorelease -p -e rc1
Summary:	DMM Readout Software Including a Configurable Recorder
License:	GPL-3.0-or-later AND LGPL-3.0-or-later
URL:		https://www.qtdmm.de
BuildSystem:	cmake
%if %{with test}
BuildOption:	-DBUILD_TESTING=ON
%endif
# Übersetzungen als eigene Dateien für %%find_lang
BuildOption:	-DQTDMM_EMBED_TRANSLATIONS=OFF
# Updates bringt dnf, keine eigene Prüfung in QtDMM
BuildOption:	-DQTDMM_UPDATE_CHECK=OFF
# Release-Tag des Quell-Archivs; für RC's %%{version}-rcX
%global	tag %{version}-rc1
# Copr (.copr/Makefile) setzt hier sein eigenes Archiv aus dem Checkout ein
Source0:	https://github.com/qtdmm/QtDMM/releases/download/%{tag}/QtDMM-%{tag}.tar.gz
BuildRequires:	appdata-tools desktop-file-utils gcc-c++
BuildRequires:	cmake(Qt6Bluetooth) cmake(Qt6LinguistTools) cmake(Qt6Multimedia) cmake(Qt6SerialPort) cmake(Qt6Svg)
BuildRequires:	cmake(hidapi)
BuildRequires:	pkgconfig(cups)
Suggests:	sigrok-cli

%description
QtDMM is a free, open-source alternative to outdated and proprietary
multimeter software. It reads more than 400 digital multimeters, including
multi-channel meters, over serial and USB cables, the network and
Bluetooth LE, shows and records the readings, and makes them available to
other programs through its SCPI server. It also controls SCPI power
supplies and function generators and can be driven by Python scripts.

%install
%cmake_install
# the licence texts go to %%{_licensedir} by %%license below
rm -rf %{buildroot}%{_datadir}/licenses/%{name}
%find_lang %{name} --with-qt

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/%{appid}.desktop
desktop-file-validate %{buildroot}%{_datadir}/applications/%{appid}.automation.desktop
appstream-util validate-relax --nonet %{buildroot}%{_metainfodir}/*.metainfo.xml
QT_QPA_PLATFORM=offscreen %ctest

%files -f %{name}.lang
%license LICENSE assets/icons/sets/LICENSE.breeze assets/icons/sets/LICENSE.oxygen
%doc AUTHORS README.md CHANGELOG.md
%{_bindir}/%{name}
%{_bindir}/%{name}-automation-editor
%{_datadir}/applications/%{appid}.desktop
%{_datadir}/applications/%{appid}.automation.desktop
%{_datadir}/mime/packages/%{appid}.xml
%{_datadir}/icons/hicolor/*/apps/%{appid}.png
%{_datadir}/icons/hicolor/scalable/apps/%{appid}.svg
%{_datadir}/icons/hicolor/*/mimetypes/%{appid}.document.*
%{_mandir}/man1/%{name}.1*
%{_prefix}/lib/udev/rules.d/70-qtdmm.rules
%{_metainfodir}/*.xml
%dir %{_datadir}/%{name}
%dir %{_datadir}/%{name}/translations
# the package qtdmm for scripts and the example scripts
%{_datadir}/%{name}/python/

%changelog
%autochangelog
