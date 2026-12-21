#!/bin/sh

set -e

cd "$(dirname "$0")"

osr=/etc/os-release; [ -r "$osr" ] || osr=/usr/lib/os-release
[ -r "$osr" ] || { echo "Unsupported OS"; exit 1; }
. "$osr"
case " ${ID:-} ${ID_LIKE:-} " in
  *alpine*) ;;
  *) echo "Not on alpine"; exit 1 ;;
esac

# The official Alpine image ships only busybox and no build toolchain; abuild
# insists on build-base (gcc, make, binutils) being installed, and the -dev
# packages provide the headers the source tree links against. abuild also
# checks the runtime depends, so install those too. apk-tools 3 caches only
# repository indexes by default; build.py's CACHE_SETTINGS symlinks
# /etc/apk/cache to /var/cache/apk (mounted as --cache-dir), so repeat
# builds download nothing.
DEPENDS="python3 libcurl libcrypto3 lua5.4-libs libxml2 acpi_call-src acpica stress-ng"
MAKEDEPS="autoconf automake pkgconf linux-headers lua5.4-dev curl-dev openssl-dev libxml2-dev"
apk add abuild build-base git $MAKEDEPS $DEPENDS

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

# abuild builds in place: APKBUILD, source tarball and the generated src/pkg
# trees all live in the working directory. Stage the source tree as a tarball
# named like an upstream release, so the APKBUILD's source/sha512sums
# machinery works unchanged.
rm -rf apkbuild
mkdir -p "apkbuild/work/nbfc-linux-$VERSION"
cp -a "$SRC/." "apkbuild/work/nbfc-linux-$VERSION/"
tar -C apkbuild/work -czf "apkbuild/nbfc-linux-$VERSION.tar.gz" "nbfc-linux-$VERSION"
SHA512=$(sha512sum "apkbuild/nbfc-linux-$VERSION.tar.gz" | cut -d' ' -f1)
cd apkbuild

# The APKBUILD, written inplace: version, arch, deps and checksum are
# substituted below, everything else is fixed. prepare() generates the
# configure script (the source tree ships configure.ac but no configure).
cat > APKBUILD <<'EOF'
pkgname=nbfc-linux
pkgver=@VERSION@
pkgrel=0
pkgdesc="Lightweight C port of NoteBook FanControl (no Mono required)"
maintainer="Benjamin Abendroth <braph93@gmx.de>"
url="https://github.com/nbfc-linux/nbfc-linux"
arch="@ARCH@"
license="GPL-3.0-or-later"
depends="@DEPENDS@"
makedepends="@MAKEDEPS@"
options="!check"
source="$pkgname-$pkgver.tar.gz"
sha512sums="@SHA512@  $pkgname-$pkgver.tar.gz"

prepare() {
  cd "$builddir"
  # The source tree ships configure.ac but no configure script; generate it.
  sh ./autogen.sh
}

build() {
  cd "$builddir"
  ./configure --prefix=/usr --sysconfdir=/etc --bindir=/usr/bin --with-init-system=openrc
  make
}

package() {
  cd "$builddir"
  make DESTDIR="$pkgdir" install
  # Alpine policy requires compressed man pages; abuild's postcheck fails on
  # uncompressed ones.
  find "$pkgdir/usr/share/man" -type f -exec gzip -9 {} +
}
EOF
sed -i -e "s|@VERSION@|$VERSION|g" -e "s|@ARCH@|$(uname -m)|g" \
  -e "s|@DEPENDS@|$DEPENDS|g" -e "s|@MAKEDEPS@|$MAKEDEPS|g" \
  -e "s|@SHA512@|$SHA512|g" APKBUILD

# abuild refuses to run as root without -F; the build happens inside a
# throwaway podman container, so that is fine here. The generated signing key
# must be trusted system-wide, or abuild's own repository index step fails
# with "UNTRUSTED signature".
abuild-keygen -a -n
cp /root/.config/abuild/*.rsa.pub /etc/apk/keys/
abuild -F

# Move the built package where build.py picks it up. abuild writes it under
# REPODEST (/root/.local/share/abuild/<repo>/<arch>/ by default).
mkdir -p /root/alpine/packages
rm -f /root/alpine/packages/*.apk
find /root/.local/share/abuild -name "nbfc-linux-$VERSION-r0.apk" -exec cp -a {} /root/alpine/packages/ \;

# Prove the package is installable: apk installs a local .apk file with
# --allow-untrusted (the signing key is not in the target's trust store).
apk add --allow-untrusted /root/alpine/packages/nbfc-linux-*.apk
nbfc --version
nbfc_service --version
ec_probe --version