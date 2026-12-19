#!/bin/bash

set -e

cd "$(dirname "$0")"

osr=/etc/os-release; [ -r "$osr" ] || osr=/usr/lib/os-release
[ -r "$osr" ] || { echo "Unsupported OS"; exit 1; }
. "$osr"
case " ${ID:-} ${ID_LIKE:-} " in
  *arch*) ;;
  *) echo "Not on arch"; exit 1 ;;
esac

# makepkg refuses root; nobody's cwd must be accessible, so build in /tmp, not /root.
cd /tmp

pacman -Sy

pacman -S --noconfirm --needed \
  git \
  base-devel \
  lua \
  libxml2

rm -rf nbfc-linux

runuser -u nobody -- git clone https://github.com/nbfc-linux/nbfc-linux

cd nbfc-linux/pkgbuilds/nbfc-linux-git

runuser -u nobody -- makepkg -d

PKG=$(ls | grep pkg.tar.zst | grep -v debug)

OUT_DIR="/root/$(basename "$0" .sh)/packages"

mkdir -p "$OUT_DIR"

cp "$PKG" "$OUT_DIR"

pacman -U --noconfirm "$OUT_DIR/$PKG"

nbfc --version
nbfc_service --version
ec_probe --version