#!/bin/sh
# Makes the Linux .deb from a release's tar.gz, so both hold the same program.
#
#   linux/deb.sh swapdeck-0.14.2-linux-x64.tar.gz [output folder]
set -eu
[ $# -ge 1 ] || { echo "usage: linux/deb.sh swapdeck-VERSION-linux-x64.tar.gz [output folder]" >&2; exit 1; }
tarball=$1
out=${2:-.}
name=$(basename "$tarball" .tar.gz)
version=${name#swapdeck-}
version=${version%-linux-x64}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
umask 022
tar -xzf "$tarball" -C "$work"
from=$work/$name
root=$work/root
lib=$root/usr/lib/swapdeck
doc=$root/usr/share/doc/swapdeck

mkdir -p "$root/DEBIAN" "$lib" "$root/usr/bin" "$doc" \
  "$root/usr/share/applications" "$root/usr/share/icons/hicolor/scalable/apps"
# The program looks for libwgpu_native.so in its own folder, also when started through the link.
install -m 755 "$from/swapdeck" "$lib/swapdeck"
install -m 644 "$from/libwgpu_native.so" "$lib/libwgpu_native.so"
ln -s ../lib/swapdeck/swapdeck "$root/usr/bin/swapdeck"
install -m 644 "$from/LICENSE" "$doc/copyright"
install -m 644 "$from"/licenses/* "$doc/"
install -m 644 "$from/docs/logo.svg" "$root/usr/share/icons/hicolor/scalable/apps/swapdeck.svg"

cat > "$root/usr/share/applications/swapdeck.desktop" <<END
[Desktop Entry]
Type=Application
Name=swapdeck
Comment=Watch and manage llama-swap
Exec=swapdeck
Icon=swapdeck
Terminal=false
Categories=Utility;Development;
END

# libvulkan1 is loaded while running, so reading the program's headers doesn't find it.
# glibc 2.38 is what the released program needs: Ubuntu 24.04, Debian 13 or newer.
cat > "$root/DEBIAN/control" <<END
Package: swapdeck
Version: $version
Architecture: amd64
Maintainer: killerapp <31700+killerapp@users.noreply.github.com>
Installed-Size: $(du -sk "$root/usr" | cut -f1)
Depends: libc6 (>= 2.38), libfontconfig1, libfreetype6, libharfbuzz0b, libvulkan1, libwayland-client0, libxcb-randr0, libxcb1, libxkbcommon0
Recommends: curl, libegl1, mesa-vulkan-drivers, openssh-client
Section: utils
Priority: optional
Homepage: https://github.com/killerapp/swapdeck
Description: desktop window for llama-swap
 See which model is loaded and what runs it, pause it all with one click,
 download and set up models, and chart what your machine has been doing.
END

dpkg-deb --root-owner-group -Zxz --build "$root" "$out/swapdeck_${version}_amd64.deb"
