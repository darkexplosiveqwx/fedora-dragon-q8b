%{!?package_release:%global package_release 1}
%{!?_unitdir:%global _unitdir %{_prefix}/lib/systemd/system}
# The compatibility library, its check program and the libcdsprpc.so link
# are private to dragon-q8b-qnn.
%global helper_dir %{_libdir}/dragon-q8b-qnn
%global __provides_exclude_from ^%{helper_dir}/.*$

Name:           dragon-q8b-qnn
Version:        0.5.0
Release:        %{package_release}%{?dist}
Summary:        Qualcomm QAIRT/QNN installer and validator for Radxa Dragon Q8B
License:        MIT
URL:            https://github.com/gjpin/fedora-dragon-q8b
# The compatibility library is compiled; QAIRT exists only for aarch64 here.
ExclusiveArch:  aarch64
BuildRequires:  gcc
BuildRequires:  systemd-rpm-macros
Requires:       bash
Requires:       coreutils
Requires:       curl
# The helper directory links libcdsprpc.so to Fedora's libcdsprpc.so.1.
Requires:       libcdsprpc.so.1()(64bit)
Requires:       glibc
# qnn-net-run, qnn-context-binary-generator and libQnnSystem.so in the SDK
# link against libatomic.so.1, which a minimal Fedora install lacks.
Requires:       libatomic.so.1()(64bit)
Requires:       unzip
Requires:       util-linux
Requires:       systemd
# 1.2.0 registers the board's DSP directories with FastRPC; this package no
# longer puts them in ADSP_LIBRARY_PATH itself.
Requires:       dragon-q8b-fastrpc >= 1.2.0
Requires:       dragon-q8b-firmware
Requires(post): systemd
Requires(preun): systemd
Requires(postun): systemd

Source0:        dragon-q8b-qnn-sync
Source1:        dragon-q8b-qnn.sh
Source2:        dragon-q8b-qnn.conf
Source4:        dragon-q8b-qnn-local.conf
Source5:        dragon-q8b-qnn-upgrade.service
Source6:        dragon-q8b-qnn-compat.c
Source7:        dragon-q8b-qnn-check.c
Source8:        dragon-q8b-qnn-abi.h

%description
Provides Fedora integration that downloads the official Qualcomm AI Runtime
(QAIRT/QNN) Community Edition directly from Qualcomm after explicit license
acceptance, verifies its pinned checksum, installs the SC8280XP HTP v68 runtime,
and validates NPU access. The proprietary SDK is not contained in this RPM.
QNN's Linux builds do not recognise the SC8280XP's soc_id; programs run with
"dragon-q8b-qnn exec" are shown the SA8295P's, the same silicon, and their
HTP graphs get the 4 MB of VTCM the board's CDSP has.
Packaged pins follow Qualcomm Software Center; after the first license accept,
later pin updates install silently when LICENSE.pdf is unchanged.

%prep
%setup -q -c -T
cp -p %{SOURCE6} %{SOURCE7} %{SOURCE8} .

%build
gcc %{build_cflags} -fPIC -fvisibility=hidden -shared %{build_ldflags} \
    -o libdragon-q8b-qnn-compat.so dragon-q8b-qnn-compat.c -ldl
gcc %{build_cflags} %{build_ldflags} -o dragon-q8b-qnn-check dragon-q8b-qnn-check.c -ldl

%install
install -Dpm0755 %{SOURCE0} %{buildroot}%{_libexecdir}/dragon-q8b-qnn-sync
sed -i 's#^QNN_HELPER_DIR=.*#QNN_HELPER_DIR=${QNN_HELPER_DIR:-%{helper_dir}}#' \
    %{buildroot}%{_libexecdir}/dragon-q8b-qnn-sync
install -Dpm0755 libdragon-q8b-qnn-compat.so %{buildroot}%{helper_dir}/libdragon-q8b-qnn-compat.so
install -Dpm0755 dragon-q8b-qnn-check %{buildroot}%{helper_dir}/dragon-q8b-qnn-check
ln -s ../libcdsprpc.so.1 %{buildroot}%{helper_dir}/libcdsprpc.so
install -d %{buildroot}%{_bindir}
ln -s ../libexec/dragon-q8b-qnn-sync %{buildroot}%{_bindir}/dragon-q8b-qnn
install -Dpm0644 %{SOURCE1} %{buildroot}%{_sysconfdir}/profile.d/dragon-q8b-qnn.sh
install -Dpm0644 %{SOURCE2} %{buildroot}%{_prefix}/lib/dragon-q8b/qnn.conf
install -Dpm0644 %{SOURCE4} %{buildroot}%{_sysconfdir}/dragon-q8b/qnn.conf
install -Dpm0644 %{SOURCE5} %{buildroot}%{_unitdir}/dragon-q8b-qnn-upgrade.service

%post
%systemd_post dragon-q8b-qnn-upgrade.service
if [ "$1" -ge 1 ] && [ -e /var/lib/dragon-q8b-qnn/accepted-license-sha256 ]; then
    /usr/bin/systemctl start --no-block dragon-q8b-qnn-upgrade.service >/dev/null 2>&1 || :
fi

%posttrans
# Earlier releases put the SDK's library directory on the system-wide library
# path with /etc/ld.so.conf.d/dragon-q8b-qnn.conf. The file is gone from the
# package; drop its entries from the linker cache as well.
/usr/sbin/ldconfig >/dev/null 2>&1 || :

%preun
%systemd_preun dragon-q8b-qnn-upgrade.service

%postun
%systemd_postun dragon-q8b-qnn-upgrade.service

%files
%dir %{_prefix}/lib/dragon-q8b
%{_prefix}/lib/dragon-q8b/qnn.conf
%dir %{_sysconfdir}/dragon-q8b
%config(noreplace) %{_sysconfdir}/dragon-q8b/qnn.conf
%config %{_sysconfdir}/profile.d/dragon-q8b-qnn.sh
%{_bindir}/dragon-q8b-qnn
%{_libexecdir}/dragon-q8b-qnn-sync
%{_unitdir}/dragon-q8b-qnn-upgrade.service
%dir %{helper_dir}
%{helper_dir}/libdragon-q8b-qnn-compat.so
%{helper_dir}/dragon-q8b-qnn-check
%{helper_dir}/libcdsprpc.so

%changelog
* Sat Dec 12 2026 Dragon Q8B Maintainers <maintainers@example.invalid> - 0.5.0-1
- Make QNN's HTP backend start on the board: "dragon-q8b-qnn exec" shows QNN
  soc_id 460 (SA8295P, the same silicon) instead of the SC8280XP's 449, which
  QNN's Linux builds do not know, and gives HTP graphs that do not set a VTCM
  size the CDSP's 4 MB instead of the SA8295P's 8 MB, falling back to soc_id
  497 (QCS6490, 2 MB) when a QAIRT release does not allow that. It also
  provides the libcdsprpc.so name that libQnnHtpV68Stub.so links against
  and puts the SDK's Python modules on PYTHONPATH.
- verify: check access to /dev/fastrpc-cdsp (fastrpc group) and whether HTP
  graphs get the VTCM size or the fallback is in use, keep the validator's report in a temporary
  directory instead of an Android path, and fail when the backend does not
  pass validation.
- Require libatomic, which the SDK's qnn-net-run and libQnnSystem.so need.
- The package is now built for aarch64 only.

* Fri Dec 11 2026 Dragon Q8B Maintainers <maintainers@example.invalid> - 0.4.0-1
- Stop adding the SDK's library directory to the system-wide library path;
  "dragon-q8b-qnn exec PROGRAM" sets it for SDK programs only.
- Add the QNN skel directory to DSP_LIBRARY_PATH as well when that variable
  is set, because FastRPC then ignores ADSP_LIBRARY_PATH.
- Retry the background SDK refresh when the download fails.

* Thu Dec 10 2026 Dragon Q8B Maintainers <maintainers@example.invalid> - 0.3.0-2
- Serialize installs with a lock, remove superseded SDK releases after a new
  one is active, and write the ld.so drop-in atomically.
- Mark the files under /etc as config and own /etc/dragon-q8b.

* Sun Aug 30 2026 Dragon Q8B Maintainers <maintainers@example.invalid> - 0.3.0-1
- Follow Software Center Community Edition pins; silent refresh after first license accept.

* Sun Aug 30 2026 Dragon Q8B Maintainers <maintainers@example.invalid> - 0.2.0-1
- Install the pinned official QAIRT SDK after explicit license acceptance.

* Sat Aug 29 2026 Dragon Q8B Maintainers <maintainers@example.invalid> - 0.1.0-1
- Initial QNN runtime synchronization service and timer.
