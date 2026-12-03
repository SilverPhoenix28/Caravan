#!/usr/bin/env bash
# Packs the Linux client into an AppImage (one file that runs on most
# distributions of the same architecture, x86_64 or aarch64, without
# installing anything).
#
#   Port/tools/linux/make_appimage.sh <build bin folder> [<output .AppImage>]
#
# Uses linuxdeploy (https://github.com/linuxdeploy/linuxdeploy, MIT), pinned
# to a release and checked by SHA-256 like the CMake dependencies; it is
# downloaded into build/tools/ on first use, or taken from $LINUXDEPLOY.
# linuxdeploy copies the libraries caravan needs, except the ones every
# system must provide its own of (glibc, libvulkan, fontconfig, freetype, X11,
# Wayland: its exclude list). The AppImage needs at least the glibc of the
# system it was built on (Ubuntu 24.04 in CI: glibc 2.39).
#
# Run from an AppImage, caravan uses the folder that holds the .AppImage as
# its data folder when no --data is given (Port/app/DataFolder.cpp), like
# caravan.app on macOS and the Windows client in its folder.
set -euo pipefail

LINUXDEPLOY_VERSION="1-alpha-20251107-1"
arch="$(uname -m)"
case "$arch" in
  x86_64)  LINUXDEPLOY_SHA256="c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d" ;;
  aarch64) LINUXDEPLOY_SHA256="620095110d693282b8ebeb244a95b5e911cf8f65f76c88b4b47d16ae6346fcff" ;;
  *) echo "make_appimage.sh: no linuxdeploy for $arch" >&2; exit 1 ;;
esac

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo="$(cd "$here/../../.." && pwd)"
bin="${1:?usage: make_appimage.sh <build bin folder> [<output .AppImage>]}"
bin="$(cd "$bin" && pwd)"
output="${2:-$bin/caravan-$arch.AppImage}"
case "$output" in /*) ;; *) output="$PWD/$output" ;; esac

[ -x "$bin/caravan" ] || { echo "no $bin/caravan: build the caravan target first" >&2; exit 1; }

linuxdeploy="${LINUXDEPLOY:-}"
if [ -z "$linuxdeploy" ]; then
  linuxdeploy="$repo/build/tools/linuxdeploy-$LINUXDEPLOY_VERSION-$arch.AppImage"
  if [ ! -x "$linuxdeploy" ]; then
    mkdir -p "$(dirname "$linuxdeploy")"
    curl -fsSL -o "$linuxdeploy.part" \
      "https://github.com/linuxdeploy/linuxdeploy/releases/download/$LINUXDEPLOY_VERSION/linuxdeploy-$arch.AppImage"
    echo "$LINUXDEPLOY_SHA256  $linuxdeploy.part" | sha256sum -c --quiet - \
      || { rm -f "$linuxdeploy.part"; echo "linuxdeploy: SHA-256 mismatch" >&2; exit 1; }
    chmod +x "$linuxdeploy.part"
    mv "$linuxdeploy.part" "$linuxdeploy"
  fi
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/AppDir"

# No FUSE on CI runners and in containers: let the AppImages (linuxdeploy and
# its appimage plugin) extract themselves instead of mounting.
export APPIMAGE_EXTRACT_AND_RUN=1
export ARCH="$arch"
(
  cd "$work"
  "$linuxdeploy" --appdir AppDir \
    --executable "$bin/caravan" \
    --desktop-file "$here/caravan.desktop" \
    --icon-file "$here/caravan.svg" \
    --output appimage
)
mv "$work"/Caravan*-"$arch".AppImage "$output"
echo "AppImage: $output"
