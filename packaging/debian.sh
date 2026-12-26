#!/bin/sh

set -e

PROJECT=nbfc-linux
FAMILY=debian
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
    *debian*|*ubuntu*) ;;  # Mint 21: ID_LIKE=ubuntu without debian
    *) die "not a debian-family system; use --no-os-check" ;;
  esac
fi

BUILD_DIR="${TMPDIR:-/tmp}/${PROJECT}.${FAMILY}.build"
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"

SRC="$BUILD_DIR/src"
DEST_DIR="$BUILD_DIR/nbfc-linux.build"
export DEBIAN_FRONTEND=noninteractive



LIBXML=libxml2
[ "${VERSION_ID:-}" = 26.04 ] && LIBXML=libxml2-16

apt update

apt install -y --no-install-recommends man-db \
  ca-certificates \
  git \
  pkgconf \
  autoconf \
  automake \
  make \
  gcc \
  libcurl4 libcurl4-openssl-dev \
  libssl-dev \
  liblua5.4-dev \
  $LIBXML libxml2-dev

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

./configure --sysconfdir=/etc --prefix=/usr --bindir=/usr/bin

make

make DESTDIR="$DEST_DIR" install

find "$DEST_DIR" -path '*/share/man/*' -type f ! -name '*.gz' -exec gzip -9 -n -f {} +

ARCH=$(dpkg --print-architecture)


mkdir -p "$PACKAGE_DIR"
rm -f "$PACKAGE_DIR"/nbfc-linux_*.deb

# fpm parity: Installed-Size as int(bytes/1024); dpkg-deb does not set it.
INSTALLED_SIZE=$(find "$DEST_DIR" -type f -not -path "$DEST_DIR/DEBIAN/*" -printf '%s\n' | awk '{s+=$1} END {printf "%d\n", s/1024}')

mkdir -p "$DEST_DIR/DEBIAN"

cat > "$DEST_DIR/DEBIAN/control" <<'EOF'
Package: nbfc-linux
Version: @VERSION@
Architecture: @ARCH@
Maintainer: Benjamin Abendroth <braph93@gmx.de>
Installed-Size: @INSTALLED_SIZE@
Depends: libc6, python3, libcurl4, liblua5.4-0, libssl3 | libssl3t64, @LIBXML@, acpica-tools, acpi-call, stress-ng
Section: utils
Priority: optional
Homepage: https://github.com/nbfc-linux/nbfc-linux
Description: NoteBook FanControl ported to Linux
EOF

sed -i \
  -e "s|@VERSION@|$VERSION|g" \
  -e "s|@ARCH@|$ARCH|g" \
  -e "s|@LIBXML@|$LIBXML|g" \
  -e "s|@INSTALLED_SIZE@|$INSTALLED_SIZE|g" \
  "$DEST_DIR/DEBIAN/control"

cat > "$DEST_DIR/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
command -v systemctl >/dev/null 2>&1 && systemctl daemon-reload || :
EOF
chmod 755 "$DEST_DIR/DEBIAN/postinst"

cat > "$DEST_DIR/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
command -v systemctl >/dev/null 2>&1 && systemctl daemon-reload || :
EOF
chmod 755 "$DEST_DIR/DEBIAN/postrm"

mkdir -p "$DEST_DIR/usr/share/doc/nbfc-linux"
cat > "$DEST_DIR/usr/share/doc/nbfc-linux/copyright" <<'EOF'
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: nbfc-linux
Source: https://github.com/nbfc-linux/nbfc-linux

Files: *
Copyright: 2021 Benjamin Abendroth
License: GPL-3+
EOF

BUILD_DATE=$(date +%F)
cat > "$DEST_DIR/usr/share/doc/nbfc-linux/changelog" <<EOF
nbfc-linux ($VERSION) stable; urgency=medium

  * Package built on $BUILD_DATE.

 -- Benjamin Abendroth <braph93@gmx.de>  $(date -R)
EOF
gzip -9 -n -f "$DEST_DIR/usr/share/doc/nbfc-linux/changelog"

# md5sums sorted bytewise (LC_ALL=C) like fpm/Ruby.
(cd "$DEST_DIR" && find . -type f -not -path './DEBIAN/*' -printf '%P\n' | LC_ALL=C sort | while IFS= read -r f; do md5sum "$f"; done) > "$DEST_DIR/DEBIAN/md5sums"

PKG="$PACKAGE_DIR/nbfc-linux_${VERSION}_${ARCH}.deb"

dpkg-deb --build --root-owner-group -Zgzip "$DEST_DIR" "$PKG"

if [ -n "$INSTALL" ]; then
  apt install -y "$PKG"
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
