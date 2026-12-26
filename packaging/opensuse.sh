#!/bin/sh

set -e

PROJECT=nbfc-linux
FAMILY=opensuse
REPO=https://github.com/nbfc-linux/nbfc-linux

die() {
  echo "$0: $1" >&2
  exit 1
}

usage() {
  cat <<EOF
Usage: $0 [OPTION]...

Builds the $PROJECT package for the $FAMILY family.

Options:
  --source <DIR>       Build the source tree in <DIR> instead of cloning
                       $REPO. The tree is copied into the build directory;
                       the original is never modified.
  --package-dir <DIR>  Copy the built package to <DIR>
                       (default: current working directory).
  --no-os-check        Build even when the OS is not of the $FAMILY family.
  --install            Install the built package after building.
  --test               Test the installed package (requires --install).
  --help               Show this help and exit.
EOF
}

SOURCE=
PACKAGE_DIR=$(pwd)
OS_CHECK=yes
INSTALL=
TEST=

while [ $# -gt 0 ]; do
  case "$1" in
    --help)
      usage
      exit 0
      ;;
    --source=*)
      SOURCE=${1#--source=}
      ;;
    --source)
      [ $# -ge 2 ] || die "--source needs a value"
      SOURCE=$2
      shift
      ;;
    --package-dir=*)
      PACKAGE_DIR=${1#--package-dir=}
      ;;
    --package-dir)
      [ $# -ge 2 ] || die "--package-dir needs a value"
      PACKAGE_DIR=$2
      shift
      ;;
    --no-os-check)
      OS_CHECK=no
      ;;
    --install)
      INSTALL=yes
      ;;
    --test)
      TEST=yes
      ;;
    *)
      die "unknown option: $1 (see --help)"
      ;;
  esac
  shift
done

if [ -n "$TEST" ] && [ -z "$INSTALL" ]; then
  die "--test requires --install"
fi

# A relative --package-dir must resolve against the caller's cwd; the script
# cd's into the build directory before delivering, so normalize here.
case "$PACKAGE_DIR" in
  /*) ;;
  *) PACKAGE_DIR="$(pwd)/$PACKAGE_DIR" ;;
esac

if [ "$(id -u)" -ne 0 ]; then
  die "must run as root"
fi

if [ "$OS_CHECK" = yes ]; then
  osr=/etc/os-release
  [ -r "$osr" ] || osr=/usr/lib/os-release
  [ -r "$osr" ] || die "cannot read os-release; use --no-os-check"
  . "$osr"
  case " ${ID:-} ${ID_LIKE:-} " in
    *opensuse*) ;;
    *) die "not an opensuse-family system; use --no-os-check" ;;
  esac
fi

BUILD_DIR="${TMPDIR:-/tmp}/${PROJECT}.${FAMILY}.build"
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"

SRC="$BUILD_DIR/src"
DEST_DIR="$BUILD_DIR/nbfc-linux.build"
RPM_TOPDIR="$BUILD_DIR/nbfc-linux.rpm"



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

# Source tree: --source copies it into the build directory (the original is
# never modified); without --source the project is cloned from GitHub.
if [ -n "$SOURCE" ]; then
  [ -d "$SOURCE" ] || die "not a directory: $SOURCE"
  cp -a "$SOURCE" "$SRC"
else
  git clone "$REPO" "$SRC"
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

mkdir -p "$RPM_TOPDIR"/BUILD "$RPM_TOPDIR"/RPMS "$RPM_TOPDIR"/SOURCES "$RPM_TOPDIR"/SPECS "$RPM_TOPDIR"/SRPMS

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


mkdir -p "$PACKAGE_DIR"
rm -f "$PACKAGE_DIR"/nbfc-linux-*.rpm

PKG=$(ls "$RPM_TOPDIR"/RPMS/*/nbfc-linux-$VERSION-1.*.rpm | head -1)

cp "$PKG" "$PACKAGE_DIR"

# Tumbleweed image excludes docs by default; override so man pages install.
mkdir -p /etc/zypp/zypp.conf.d
printf '[main]\nrpm.install.excludedocs = false\n' > /etc/zypp/zypp.conf.d/99-nbfc-docs.conf
if [ -n "$INSTALL" ]; then
  zypper -n install --allow-unsigned-rpm "$PACKAGE_DIR/$(basename "$PKG")"
fi
if [ -n "$TEST" ]; then
  man -w nbfc >/dev/null 2>&1 || { echo "nbfc.1 man page not available after install"; exit 1; }
  man -w ec_probe >/dev/null 2>&1 || { echo "ec_probe.1 man page not available after install"; exit 1; }
  man -w nbfc_service >/dev/null 2>&1 || { echo "nbfc_service.1 man page not available after install"; exit 1; }
  man -w nbfc_service.json >/dev/null 2>&1 || { echo "nbfc_service.json.5 man page not available after install"; exit 1; }
  man -w nbfc.faq >/dev/null 2>&1 || { echo "nbfc.faq.7 man page not available after install"; exit 1; }
  nbfc --version
  nbfc_service --version
  ec_probe --version
fi
