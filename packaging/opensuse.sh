#!/bin/bash

DEST_DIR=/tmp/nbfc-linux.build
RPM_TOPDIR=/tmp/nbfc-linux.rpm

set -e

cd "$(dirname "$0")"

osr=/etc/os-release; [ -r "$osr" ] || osr=/usr/lib/os-release
[ -r "$osr" ] || { echo "Unsupported OS"; exit 1; }
. "$osr"
case " ${ID:-} ${ID_LIKE:-} " in
  *opensuse*) ;;
  *) echo "Not on opensuse"; exit 1 ;;
esac

zypper -n --gpg-auto-import-keys refresh

zypper -n --gpg-auto-import-keys dup

zypper -n --gpg-auto-import-keys install --no-recommends man \
  git \
  automake \
  autoconf \
  gcc \
  libcurl-devel \
  libopenssl-devel \
  pkgconf \
  lua54-devel \
  libxml2-devel \
  rpm-build

# With an argument, build that source tree instead of cloning from GitHub.
if [ $# -ge 1 ]; then
  [ -d "$1" ] || { echo "Not a directory: $1"; exit 1; }
  SRC="$1"
else
  rm -rf nbfc-linux
  git clone https://github.com/nbfc-linux/nbfc-linux
  SRC=nbfc-linux
fi

cd "$SRC"

VERSION=$(grep AC_INIT ./configure.ac | grep -Eo '[0-9]+\.[0-9]+\.[0-9]+')

./autogen.sh

./configure --sysconfdir=/etc --prefix=/usr

make

make DESTDIR="$DEST_DIR" install

find "$DEST_DIR" -path '*/share/man/*' -type f ! -name '*.gz' -exec gzip -9 -f {} +
# rpmlint env-script-interpreter: use the direct interpreter path instead of /usr/bin/env
sed -i '1s|^#!/usr/bin/env python3$|#!/usr/bin/python3|' "$DEST_DIR/usr/lib/nbfc/make_graph.py"

mkdir -p "$RPM_TOPDIR"/{BUILD,RPMS,SOURCES,SPECS,SRPMS}

# fpm parity: files only (+ /etc dirs; top-level dirs would conflict with the
# filesystem package); paths with spaces break rpm -f filelists -> one glob entry.
(cd "$DEST_DIR" && { find usr etc bin ! -type d; find etc -mindepth 1 -type d; } | sed 's|^|/|' | LC_ALL=C sort | grep -v ' '; echo '/usr/share/nbfc/configs/*') > "$RPM_TOPDIR/SPECS/nbfc-linux.filelist"

cat > "$RPM_TOPDIR/SPECS/nbfc-linux.spec" <<'EOF'
Name:           nbfc-linux
Version:        @VERSION@
Release:        1
Summary:        NoteBook FanControl ported to Linux
License:        GPL-3.0-or-later
URL:            https://github.com/nbfc-linux/nbfc-linux
Packager:       Benjamin Abendroth <braph93@gmx.de>
Requires:       acpica
Requires:       stress-ng
Requires:       /bin/sh
Requires:       /usr/bin/env

# fpm parity: keep shebang Requires literal (rpm normalizes them)
%define __script_requires /usr/bin/true


%description
NoteBook FanControl ported to Linux

%install
mkdir -p %{buildroot}
cp -a @DEST_DIR@/usr @DEST_DIR@/etc @DEST_DIR@/bin %{buildroot}/

%files -f @RPM_TOPDIR@/SPECS/nbfc-linux.filelist

%post
command -v systemctl >/dev/null 2>&1 && systemctl daemon-reload || :

%postun
command -v systemctl >/dev/null 2>&1 && systemctl daemon-reload || :
EOF

sed -i \
  -e "s|@VERSION@|$VERSION|g" \
  -e "s|@DEST_DIR@|$DEST_DIR|g" \
  -e "s|@RPM_TOPDIR@|$RPM_TOPDIR|g" \
  "$RPM_TOPDIR/SPECS/nbfc-linux.spec"

cat >> "$RPM_TOPDIR/SPECS/nbfc-linux.spec" <<EOF
%changelog
* $(LC_ALL=C date '+%a %b %d %Y') Benjamin Abendroth <braph93@gmx.de> - $VERSION-1
- Update to $VERSION
EOF

rpmbuild --define "_topdir $RPM_TOPDIR" -bb "$RPM_TOPDIR/SPECS/nbfc-linux.spec"

OUT_DIR="/root/$(basename "$0" .sh)/packages"

mkdir -p "$OUT_DIR"

PKG=$(ls "$RPM_TOPDIR"/RPMS/*/*.rpm | head -1)

cp "$PKG" "$OUT_DIR"

# Tumbleweed image excludes docs by default; override so man pages install.
mkdir -p /etc/zypp/zypp.conf.d
printf '[main]\nrpm.install.excludedocs = false\n' > /etc/zypp/zypp.conf.d/99-nbfc-docs.conf
zypper -n install --allow-unsigned-rpm "$OUT_DIR/$(basename "$PKG")"

man -w nbfc >/dev/null 2>&1 || { echo "nbfc.1 man page not available after install"; exit 1; }
man -w ec_probe >/dev/null 2>&1 || { echo "ec_probe.1 man page not available after install"; exit 1; }
man -w nbfc_service >/dev/null 2>&1 || { echo "nbfc_service.1 man page not available after install"; exit 1; }
man -w nbfc_service.json >/dev/null 2>&1 || { echo "nbfc_service.json.5 man page not available after install"; exit 1; }
man -w nbfc.faq >/dev/null 2>&1 || { echo "nbfc.faq.7 man page not available after install"; exit 1; }

nbfc --version
nbfc_service --version
ec_probe --version
