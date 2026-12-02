#!/bin/bash
# Run the Octave test suite on the host (Linux, macOS, or Windows MSYS2 bash). Used by CI and,
# inside the container, by scripts/test.sh. Run from the repository root.
#   RR_SOURCE_DIR  upstream robotraconteur source (default ../robotraconteur)
#   RR_BUILD_DIR   upstream build tree containing robotraconteur_test_server (default build/rr-build)
#   RR_OCT_OUT     directory with RobotRaconteurOct.oct (default build/oct-build/out/Octave)
#   OCTAVE_CLI     octave executable (default octave-cli)
# Usage: scripts/run_tests_native.sh [test names...]
set -u
RR_SOURCE_DIR="${RR_SOURCE_DIR:-../robotraconteur}"
RR_BUILD_DIR="${RR_BUILD_DIR:-build/rr-build}"
export RR_OCT_OUT="${RR_OCT_OUT:-build/oct-build/out/Octave}"
OCTAVE_CLI="${OCTAVE_CLI:-octave-cli}"
mkdir -p build

TESTS=""
for t in "$@"; do TESTS="$TESTS,'$t'"; done
if [ -n "$TESTS" ]; then OCT_EVAL="run_tests({${TESTS:1}})"; else OCT_EVAL="run_tests()"; fi

SERVER=$(find "$RR_BUILD_DIR" -type f \( -name robotraconteur_test_server -o -name robotraconteur_test_server.exe \) | head -1)
if [ -z "$SERVER" ]; then
  echo "robotraconteur_test_server not found in $RR_BUILD_DIR"
  exit 1
fi

# The test server exits when stdin closes; keep it open
"$SERVER" --robotraconteur-tcp-port=22222 > build/test_server.log 2>&1 < <(sleep 100000) &
SPID=$!
"$OCTAVE_CLI" --no-gui --norc -p "$RR_OCT_OUT" -p test \
  --eval "OctaveServerTestServer(${SERVER_TEST_DURATION:-3600})" > build/octave_test_server.log 2>&1 &
OPID=$!
sleep "${SERVER_START_WAIT:-3}"

export ROBOTRACONTEUR_TEST_DATA="$RR_SOURCE_DIR/test/data"
export ROBOTRACONTEUR_ROBDEF_PATH="$RR_SOURCE_DIR/test/robdef"
export OCTAVE_CLI
if command -v timeout > /dev/null; then TO="timeout ${TEST_TIMEOUT:-900}"; else TO=""; fi
$TO "$OCTAVE_CLI" --no-gui --norc -p "$RR_OCT_OUT" -p test --eval "$OCT_EVAL"
RET=$?
kill $SPID $OPID 2> /dev/null
if [ $RET -ne 0 ]; then
  echo "---- test_server.log ----"; tail -50 build/test_server.log
  echo "---- octave_test_server.log ----"; tail -50 build/octave_test_server.log
fi
exit $RET
