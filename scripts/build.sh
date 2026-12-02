#!/bin/bash
# Build the Octave binding (-j2) inside podman. Requires scripts/build_rr.sh to have run first.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
BUILD_TYPE="${BUILD_TYPE:-Release}"
"$HERE/podman_run.sh" bash -c "
set -e
cmake -S . -B build/oct-build -G Ninja -DCMAKE_BUILD_TYPE=$BUILD_TYPE -DRR_SOURCE_DIR=/work/robotraconteur
cmake --build build/oct-build -j2
"
