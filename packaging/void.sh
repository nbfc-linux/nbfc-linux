#!/bin/sh

set -e

PROJECT=nbfc-linux
FAMILY=void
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
    *void*) ;;
    *) die "not a void-family system; use --no-os-check" ;;
  esac
fi

BUILD_DIR="${TMPDIR:-/tmp}/${PROJECT}.${FAMILY}.build"
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"

SRC="$BUILD_DIR/src"



# The official Void images contain no bash; xbps-src and all of its build
# stages need one, so install it (plus git) before anything else. xbps keeps
# every downloaded package in /var/cache/xbps; build.py mounts that directory
# as --cache-dir, so repeat builds download nothing.
xbps-install -Sy -y bash git

# Source tree: --source copies it into the build directory (the original is
# never modified); without --source the project is cloned from GitHub.
if [ -n "$SOURCE" ]; then
  [ -d "$SOURCE" ] || die "not a directory: $SOURCE"
  cp -a "$SOURCE" "$SRC"
else
  git clone "$REPO" "$SRC"
fi

VERSION=$(grep AC_INIT "$SRC/configure.ac" | grep -Eo '[0-9]+\.[0-9]+\.[0-9]+')

# xbps-src builds inside a throwaway checkout of void-packages. Stage the
# source tree there: inside the build chroot the checkout is always mounted at
# /void-packages, so the template can find the staged tree via its own path.
rm -rf "$BUILD_DIR/void-packages"
git clone --depth 1 https://github.com/void-linux/void-packages "$BUILD_DIR/void-packages"
mkdir -p "$BUILD_DIR/void-packages/srcpkgs/nbfc-linux" "$BUILD_DIR/void-packages/local-src"
cp -a "$SRC/." "$BUILD_DIR/void-packages/local-src/"

# The xbps template, written inplace: version is substituted below, everything
# else is fixed. do_fetch/do_extract replace the distfile machinery: the
# sources come from the staged local-src tree, not from upstream tarballs.
cat > "$BUILD_DIR/void-packages/srcpkgs/nbfc-linux/template" <<'EOF'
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
sed -i -e "s|@VERSION@|$VERSION|g" "$BUILD_DIR/void-packages/srcpkgs/nbfc-linux/template"

# xbps-src refuses to run as root unless XBPS_ALLOW_CHROOT_BREAKOUT is set;
# the build happens inside a throwaway podman container, so that is fine here.
export XBPS_ALLOW_CHROOT_BREAKOUT=yes
# -H points the xbps-src hostdir (build dependency cache repocache-<arch>,
# binpkgs) at the persistent xbps cache directory, so repeat builds that share
# the --cache-dir mount download nothing twice.
cd "$BUILD_DIR/void-packages"
./xbps-src -H /var/cache/xbps/hostdir pkg nbfc-linux

# Move the built package(s) where build.py picks them up.
# Name-specific glob: the shared hostdir/binpkgs cache accumulates one package
# per project; a loose *.xbps glob would copy them all and break build.py's
# "exactly one package" check.
mkdir -p "$PACKAGE_DIR"
rm -f "$PACKAGE_DIR"/nbfc-linux-*.xbps
cp -a /var/cache/xbps/hostdir/binpkgs/nbfc-linux-${VERSION}_*.xbps "$PACKAGE_DIR"/

# Prove the package is installable: xbps-install takes package names, not file
# paths, so index the built package as a local repository and install from it.
xbps-rindex -a "$PACKAGE_DIR"/nbfc-linux-*.xbps
if [ -n "$INSTALL" ]; then
  xbps-install -y -R "$PACKAGE_DIR" nbfc-linux
fi
if [ -n "$TEST" ]; then
  nbfc --version
  nbfc_service --version
  ec_probe --version
fi
