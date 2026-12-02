#!/bin/bash
# Build an Ubuntu/Debian package (octave-robotraconteur) from a built binding.
# Uses the system Octave, Boost and OpenSSL; dependencies are computed with dpkg-shlibdeps.
# Usage: scripts/make_deb.sh <oct-out-dir> <dist-dir>
set -euo pipefail
OUT="$(cd "$1" && pwd)"
mkdir -p "$2"
DIST="$(cd "$2" && pwd)"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(cat "$ROOT/VERSION")"
OCTAVE_CLI="${OCTAVE_CLI:-octave-cli}"
ARCH="$(dpkg --print-architecture)"
OCT_VER="$("$OCTAVE_CLI" --norc --eval 'disp(OCTAVE_VERSION)')"
# API-versioned site directory for compiled files, e.g.
# /usr/lib/x86_64-linux-gnu/octave/site/oct/api-v58/x86_64-pc-linux-gnu
OCT_DIR="$("$OCTAVE_CLI" --norc --eval 'p=strsplit(path,pathsep); i=find(~cellfun(@isempty,regexp(p,"site/oct/api-v[0-9]+/")),1); disp(p{i})')"
M_DIR=/usr/share/octave/site/m/robotraconteur

PKG=octave-robotraconteur
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/pkg$OCT_DIR" "$STAGE/pkg$M_DIR" "$STAGE/pkg/usr/share/doc/$PKG" "$STAGE/pkg/DEBIAN"
cp -r "$OUT"/* "$STAGE/pkg$M_DIR/"
mv "$STAGE/pkg$M_DIR/RobotRaconteurOct.oct" "$STAGE/pkg$OCT_DIR/"
strip --strip-unneeded "$STAGE/pkg$OCT_DIR/RobotRaconteurOct.oct"
chmod 644 "$STAGE/pkg$OCT_DIR/RobotRaconteurOct.oct"
cp "$ROOT/COPYING" "$STAGE/pkg/usr/share/doc/$PKG/copyright"
find "$STAGE/pkg" -type d -exec chmod 755 {} +

# dpkg-shlibdeps needs a debian/control in the working directory
mkdir -p "$STAGE/debian"
printf 'Source: %s\n\nPackage: %s\nArchitecture: any\n' "$PKG" "$PKG" > "$STAGE/debian/control"
SHLIBS="$(cd "$STAGE" && dpkg-shlibdeps -O "pkg$OCT_DIR/RobotRaconteurOct.oct" 2>/dev/null | sed -n 's/^shlibs:Depends=//p')"
OCT_MM="${OCT_VER%.*}"
cat > "$STAGE/pkg/DEBIAN/control" <<CONTROL
Package: $PKG
Version: $VERSION-1
Architecture: $ARCH
Maintainer: Robot Raconteur Octave <noreply@robotraconteur.com>
Depends: octave (>= $OCT_MM), octave (<< $OCT_MM.99), $SHLIBS
Section: math
Priority: optional
Homepage: https://github.com/robotraconteur/robotraconteur
Description: Robot Raconteur communication framework for GNU Octave
 Native GNU Octave binding for Robot Raconteur, a communication framework
 for robotics, automation and IoT. Provides the RobotRaconteur class with
 the same API as the Robot Raconteur MATLAB toolbox. Built for Octave $OCT_VER.
CONTROL
NAME="${PKG}_${VERSION}-1_octave${OCT_MM}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$STAGE/pkg" "$DIST/$NAME" > /dev/null
echo "$DIST/$NAME"
dpkg-deb -I "$DIST/$NAME" | sed -n '/Depends/p'
