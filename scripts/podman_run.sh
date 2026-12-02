#!/bin/bash
# Run a command in the rr-octave-dev container, no network.
# Mounts upstream robotraconteur read-only and this repo read-write.
HERE="$(cd "$(dirname "$0")/.." && pwd)"
RR_SRC="${RR_SRC:-$(cd "$HERE/../robotraconteur" && pwd)}"
exec podman run --rm --network=none --memory=3g --memory-swap=3g ${PODMAN_EXTRA_ARGS} \
  -e CMAKE_BUILD_PARALLEL_LEVEL=2 \
  -v "$RR_SRC":/work/robotraconteur:ro,z \
  -v "$HERE":/work/robotraconteur_octave:z \
  -w /work/robotraconteur_octave \
  rr-octave-dev "$@"
