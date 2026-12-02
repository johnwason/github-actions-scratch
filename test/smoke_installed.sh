#!/bin/bash
# Smoke test an installed package: Octave service + Octave client, no build tree needed.
# Run from the repository root. OCT_PRE is Octave code run first, e.g. "pkg load robotraconteur;".
set -u
OCTAVE_CLI="${OCTAVE_CLI:-octave-cli}"
OCT_PRE="${OCT_PRE:-}"
mkdir -p build
"$OCTAVE_CLI" --no-gui --norc -p test --eval "${OCT_PRE} OctaveServerTestServer(300)" > build/smoke_server.log 2>&1 &
SPID=$!
sleep 5
"$OCTAVE_CLI" --no-gui --norc -p test --eval "${OCT_PRE} disp(which('RobotRaconteurOct')); OctaveServerTestClient(); RobotRaconteur.Shutdown(); exit(0)"
RET=$?
kill $SPID 2> /dev/null
if [ $RET -ne 0 ]; then echo "---- server log ----"; cat build/smoke_server.log; fi
exit $RET
