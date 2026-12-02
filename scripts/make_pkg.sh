#!/bin/bash
# Build an Octave package tarball ("pkg install" format) containing the prebuilt binding.
# Usage: scripts/make_pkg.sh <oct-out-dir> <dist-dir> <platform-tag>
set -euo pipefail
OUT="$(cd "$1" && pwd)"
mkdir -p "$2"
DIST="$(cd "$2" && pwd)"
PLATFORM="$3"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(cat "$ROOT/VERSION")"
OCTAVE_CLI="${OCTAVE_CLI:-octave-cli}"
OCT_VER="$("$OCTAVE_CLI" --norc --eval 'disp(OCTAVE_VERSION)' | tr -d '\r')"
OCT_MM="${OCT_VER%.*}"
OCT_MAJOR="${OCT_VER%%.*}"

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
P="$STAGE/robotraconteur"
mkdir -p "$P/inst"
cp -r "$OUT"/* "$P/inst/"
case "$PLATFORM" in
  macos*) strip -x "$P/inst/RobotRaconteurOct.oct" ;;
  windows*) strip --strip-unneeded "$P/inst/RobotRaconteurOct.oct" ;;
esac
cp "$ROOT/COPYING" "$P/COPYING"
cat > "$P/DESCRIPTION" <<DESC
Name: robotraconteur
Version: $VERSION
Date: $(date +%Y-%m-%d)
Author: Wason Technology, LLC
Maintainer: Wason Technology, LLC
Title: Robot Raconteur
Description: Native GNU Octave binding for Robot Raconteur, a communication
 framework for robotics, automation and IoT. Prebuilt for Octave $OCT_VER ($PLATFORM).
Depends: octave (>= $OCT_MAJOR.0.0), octave (< $((OCT_MAJOR + 1)).0.0)
License: Apache-2.0
Categories: Robotics
Url: https://github.com/robotraconteur/robotraconteur
DESC
NAME="robotraconteur-$VERSION-octave$OCT_MM-$PLATFORM.tar.gz"
tar -C "$STAGE" -czf "$DIST/$NAME" robotraconteur
echo "$DIST/$NAME"
