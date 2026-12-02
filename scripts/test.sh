#!/bin/bash
# Run the Octave test suite in podman (no network; tests use container loopback only).
# Usage: scripts/test.sh [test names...]
# Env: OCT_OUT=build/oct-asan/out/Octave ASAN=1 to run under AddressSanitizer
HERE="$(cd "$(dirname "$0")" && pwd)"
TESTS=""
for t in "$@"; do TESTS="$TESTS,'$t'"; done
if [ -n "$TESTS" ]; then OCT_EVAL="run_tests({${TESTS:1}})"; else OCT_EVAL="run_tests()"; fi
OCT_OUT="${OCT_OUT:-build/oct-build/out/Octave}"
"$HERE/podman_run.sh" bash -c "
export RR_OCT_OUT=$OCT_OUT
if [ -n \"$ASAN\" ]; then export LD_PRELOAD=\$(gcc -print-file-name=libasan.so) ASAN_OPTIONS=detect_leaks=0:abort_on_error=1:allocator_may_return_null=1; fi
SERVER=\$(find build/rr-build -name robotraconteur_test_server -type f | head -1)
\$SERVER --robotraconteur-tcp-port=22222 > build/test_server.log 2>&1 < <(sleep infinity) &
SPID=\$!
# Octave service for the server test
octave-cli --no-gui --norc -p \$RR_OCT_OUT -p test --eval \"OctaveServerTestServer(\${SERVER_TEST_DURATION:-3600})\" > build/octave_test_server.log 2>&1 &
OPID=\$!
sleep 2
export ROBOTRACONTEUR_TEST_DATA=/work/robotraconteur/test/data
export ROBOTRACONTEUR_ROBDEF_PATH=/work/robotraconteur/test/robdef
timeout \${TEST_TIMEOUT:-600} octave-cli --no-gui --norc -p \$RR_OCT_OUT -p test --eval \"$OCT_EVAL\"
RET=\$?
kill \$SPID \$OPID 2>/dev/null
exit \$RET
"
