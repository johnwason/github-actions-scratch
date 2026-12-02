#!/bin/bash
# Build upstream Robot Raconteur core + RobotRaconteurGen + C++ test server (-j2) inside podman.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
"$HERE/podman_run.sh" bash -c '
set -e
cmake -S /work/robotraconteur -B build/rr-build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_GEN=ON -DBUILD_TESTING=ON \
  -DBUILD_PYTHON3=OFF -DBUILD_PYTHON=OFF -DBUILD_NET=OFF -DBUILD_JAVA=OFF \
  -DCMAKE_INSTALL_PREFIX=/work/robotraconteur_octave/build/rr-install
cmake --build build/rr-build -j2 --target RobotRaconteurCore RobotRaconteurGen robotraconteur_test_server
'
