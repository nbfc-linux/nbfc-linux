#!/bin/sh

set -e

PROJECT=nbfc-linux
FAMILY=alpine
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
    *alpine*) ;;
    *) die "not an alpine-family system; use --no-os-check" ;;
  esac
fi

BUILD_DIR="${TMPDIR:-/tmp}/${PROJECT}.${FAMILY}.build"
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"

SRC="$BUILD_DIR/src"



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

# Source tree: --source copies it into the build directory (the original is
# never modified); without --source the project is cloned from GitHub.
if [ -n "$SOURCE" ]; then
  [ -d "$SOURCE" ] || die "not a directory: $SOURCE"
  cp -a "$SOURCE" "$SRC"
else
  git clone "$REPO" "$SRC"
fi

VERSION=$(grep AC_INIT "$SRC/configure.ac" | grep -Eo '[0-9]+\.[0-9]+\.[0-9]+')

# abuild builds in place: APKBUILD, source tarball and the generated src/pkg
# trees all live in the working directory. Stage the source tree as a tarball
# named like an upstream release, so the APKBUILD's source/sha512sums
# machinery works unchanged.
rm -rf "$BUILD_DIR/apkbuild"
mkdir -p "$BUILD_DIR/apkbuild/work/nbfc-linux-$VERSION"
cp -a "$SRC/." "$BUILD_DIR/apkbuild/work/nbfc-linux-$VERSION/"
tar -C "$BUILD_DIR/apkbuild/work" -czf "$BUILD_DIR/apkbuild/nbfc-linux-$VERSION.tar.gz" "nbfc-linux-$VERSION"
SHA512=$(sha512sum "$BUILD_DIR/apkbuild/nbfc-linux-$VERSION.tar.gz" | cut -d' ' -f1)
cd "$BUILD_DIR/apkbuild"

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
mkdir -p "$PACKAGE_DIR"
rm -f "$PACKAGE_DIR"/nbfc-linux-*.apk
find /root/.local/share/abuild -name "nbfc-linux-$VERSION-r0.apk" -exec cp -a {} "$PACKAGE_DIR"/ \;

# Prove the package is installable: apk installs a local .apk file with
# --allow-untrusted (the signing key is not in the target's trust store).
if [ -n "$INSTALL" ]; then
  apk add --allow-untrusted "$PACKAGE_DIR"/nbfc-linux-*.apk
fi
if [ -n "$TEST" ]; then
  nbfc --version
  nbfc_service --version
  ec_probe --version
fi
