#!/bin/bash
# Run the Octave test suite in podman (no network; tests use container loopback only).
# Usage: scripts/test.sh [test names...]
# Env: OCT_OUT=build/oct-asan/out/Octave ASAN=1 to run under AddressSanitizer
HERE="$(cd "$(dirname "$0")" && pwd)"
OCT_OUT="${OCT_OUT:-build/oct-build/out/Octave}"
ARGS="$*"
"$HERE/podman_run.sh" bash -c "
export RR_OCT_OUT=$OCT_OUT RR_SOURCE_DIR=/work/robotraconteur RR_BUILD_DIR=build/rr-build
export TEST_TIMEOUT=${TEST_TIMEOUT:-900} SERVER_TEST_DURATION=${SERVER_TEST_DURATION:-3600}
if [ -n \"${ASAN:-}\" ]; then export LD_PRELOAD=\$(gcc -print-file-name=libasan.so) ASAN_OPTIONS=detect_leaks=0:abort_on_error=1:allocator_may_return_null=1; fi
scripts/run_tests_native.sh $ARGS
"
