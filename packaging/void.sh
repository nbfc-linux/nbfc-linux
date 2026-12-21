#!/bin/sh

set -e

cd "$(dirname "$0")"

osr=/etc/os-release; [ -r "$osr" ] || osr=/usr/lib/os-release
[ -r "$osr" ] || { echo "Unsupported OS"; exit 1; }
. "$osr"
case " ${ID:-} ${ID_LIKE:-} " in
  *void*) ;;
  *) echo "Not on void"; exit 1 ;;
esac

# The official Void images contain no bash; xbps-src and all of its build
# stages need one, so install it (plus git) before anything else. xbps keeps
# every downloaded package in /var/cache/xbps; build.py mounts that directory
# as --cache-dir, so repeat builds download nothing.
xbps-install -Sy -y bash git

# With an argument, build that source tree instead of cloning from GitHub.
if [ $# -ge 1 ]; then
  [ -d "$1" ] || { echo "Not a directory: $1"; exit 1; }
  SRC="$1"
else
  rm -rf nbfc-linux
  git clone https://github.com/nbfc-linux/nbfc-linux
  SRC=nbfc-linux
fi

VERSION=$(grep AC_INIT "$SRC/configure.ac" | grep -Eo '[0-9]+\.[0-9]+\.[0-9]+')

# xbps-src builds inside a throwaway checkout of void-packages. Stage the
# source tree there: inside the build chroot the checkout is always mounted at
# /void-packages, so the template can find the staged tree via its own path.
rm -rf void-packages
git clone --depth 1 https://github.com/void-linux/void-packages
mkdir -p void-packages/srcpkgs/nbfc-linux void-packages/local-src
cp -a "$SRC/." void-packages/local-src/

# The xbps template, written inplace: version is substituted below, everything
# else is fixed. do_fetch/do_extract replace the distfile machinery: the
# sources come from the staged local-src tree, not from upstream tarballs.
cat > void-packages/srcpkgs/nbfc-linux/template <<'EOF'
# Template file for 'nbfc-linux'
pkgname=nbfc-linux
version=@VERSION@
revision=1
short_desc="Lightweight C port of NoteBook FanControl (no Mono required)"
maintainer="Benjamin Abendroth <braph93@gmx.de>"
license="GPL-3.0-or-later"
homepage="https://github.com/nbfc-linux/nbfc-linux"
build_style=gnu-configure
configure_args="--prefix=/usr --sysconfdir=/etc --bindir=/usr/bin --with-init-system=openrc"
hostmakedepends="autoconf automake pkg-config"
makedepends="libcurl-devel openssl-devel lua54-devel libxml2-devel"
depends="python3 libcurl libcrypto3 lua54 libxml2 acpi_call-dkms acpica-utils stress-ng"
# void.sh stages the source tree (local tree or git clone) in local-src/ of
# the void-packages checkout; the template copies it into $wrksrc itself,
# so there is no distfile to fetch.
do_fetch() {
    true
}
do_extract() {
    cp -a "$XBPS_DISTDIR/local-src/." "$wrksrc/"
    # The source tree ships configure.ac but no configure script; generate it.
    sh ./autogen.sh
}
EOF
sed -i -e "s|@VERSION@|$VERSION|g" void-packages/srcpkgs/nbfc-linux/template

# xbps-src refuses to run as root unless XBPS_ALLOW_CHROOT_BREAKOUT is set;
# the build happens inside a throwaway podman container, so that is fine here.
export XBPS_ALLOW_CHROOT_BREAKOUT=yes
# -H points the xbps-src hostdir (build dependency cache repocache-<arch>,
# binpkgs) at the persistent xbps cache directory, so repeat builds that share
# the --cache-dir mount download nothing twice.
cd void-packages
./xbps-src -H /var/cache/xbps/hostdir pkg nbfc-linux

# Move the built package(s) where build.py picks them up.
# Name-specific glob: the shared hostdir/binpkgs cache accumulates one package
# per project; a loose *.xbps glob would copy them all and break build.py's
# "exactly one package" check.
mkdir -p /root/void/packages
rm -f /root/void/packages/*.xbps
cp -a /var/cache/xbps/hostdir/binpkgs/nbfc-linux-*.xbps /root/void/packages/

# Prove the package is installable: xbps-install takes package names, not file
# paths, so index the built package as a local repository and install from it.
xbps-rindex -a /root/void/packages/nbfc-linux-*.xbps
xbps-install -y -R /root/void/packages nbfc-linux
nbfc --version
nbfc_service --version
ec_probe --version