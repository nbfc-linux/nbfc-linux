#!/bin/bash

DEST_DIR=/tmp/nbfc-linux.build

set -e
export DEBIAN_FRONTEND=noninteractive

cd "$(dirname "$0")"

osr=/etc/os-release; [ -r "$osr" ] || osr=/usr/lib/os-release
[ -r "$osr" ] || { echo "Unsupported OS"; exit 1; }
. "$osr"
case " ${ID:-} ${ID_LIKE:-} " in
  *debian*|*ubuntu*) ;;  # Mint 21: ID_LIKE=ubuntu without debian
  *) echo "Not on debian"; exit 1 ;;
esac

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

./configure --sysconfdir=/etc --prefix=/usr --bindir=/usr/bin

make

make DESTDIR="$DEST_DIR" install

find "$DEST_DIR" -path '*/share/man/*' -type f ! -name '*.gz' -exec gzip -9 -n -f {} +

ARCH=$(dpkg --print-architecture)

OUT_DIR="/root/$(basename "$0" .sh)/packages"

mkdir -p "$OUT_DIR"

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

PKG="$OUT_DIR/nbfc-linux_${VERSION}_${ARCH}.deb"

dpkg-deb --build --root-owner-group -Zgzip "$DEST_DIR" "$PKG"

apt install -y "$PKG"

man -w nbfc >/dev/null 2>&1 || { echo "nbfc.1 man page not available after install"; exit 1; }
man -w ec_probe >/dev/null 2>&1 || { echo "ec_probe.1 man page not available after install"; exit 1; }
man -w nbfc_service >/dev/null 2>&1 || { echo "nbfc_service.1 man page not available after install"; exit 1; }
man -w nbfc_service.json >/dev/null 2>&1 || { echo "nbfc_service.json.5 man page not available after install"; exit 1; }
man -w nbfc.faq >/dev/null 2>&1 || { echo "nbfc.faq.7 man page not available after install"; exit 1; }

nbfc --version
nbfc_service --version
ec_probe --version
