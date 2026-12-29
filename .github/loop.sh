#!/bin/bash
# loop.sh COPIES SECONDS MODE: run the test in COPIES parallel containers until SECONDS have passed.
# MODE full: the Java loopback test. A number: CrashLoop repeating its later phases for that many seconds per process.
# out/results.tsv: seconds, exit code, kind. 4th column: CrashLoop passes. Aborts keep log, gdb.*.txt and core.*; other failures keep the log
N=$1; MODE=$3; END=$((SECONDS + $2)); mkdir -p out; : > out/results.tsv
one() {
  local i=0
  while [ $SECONDS -lt $END ]; do
    i=$((i+1)); local d=$PWD/w/$1; sudo rm -rf "$d"; mkdir -p "$d"; local t=$SECONDS
    docker run --rm --platform linux/arm/v7 --network=none --ulimit core=0 --cap-add=SYS_PTRACE --security-opt seccomp=unconfined \
      -v "$PWD/build":/build:ro -v "$PWD/cls":/cls:ro -v "$d":/work -w /work -e MODE=$MODE rr-java bash -c '
        L=$(grep -m1 "^/usr/bin/java " /build/test/out/scripts/test_java_loopback | sed "s/ \"\$@\"\$//"); [ -n "$L" ] || { echo "no java line"; exit 99; }
        [ "$MODE" = full ] || L=$(sed "s#RobotRaconteurJavaTest.jar#&:/cls#; s#RobotRaconteurJavaTest loopback#CrashLoop $MODE#" <<<"$L")
        export LD_PRELOAD=/abrt_gdb.so; eval "timeout -k 10 900 $L"' > "$d/log" 2>&1
    local rc=$? k=ok
    if [ $rc = 134 ] || grep -q "Assertion .* failed" "$d/log"; then k=ABORT
    elif [ $rc != 0 ]; then k=fail; fi
    printf '%s\t%s\t%s\t%s\n' $((SECONDS - t)) $rc $k "$(grep -c "TestAsync$" "$d/log")" >> out/results.tsv
    if [ $k = ABORT ]; then
      sudo chmod -R a+rX "$d"; mkdir -p "out/abort_$1_$i"
      cp "$d"/log "$d"/gdb.*.txt "$d"/hs_err* "out/abort_$1_$i/" 2>/dev/null
      [ "$(ls out/*.core.gz 2>/dev/null | wc -l)" -lt 2 ] && for c in "$d"/core.*; do [ -f "$c" ] && gzip -1 < "$c" > "out/abort_$1_$i.core.gz"; done
    elif [ $k = fail ]; then cp "$d/log" "out/fail_$1_$i.log"; fi
    [ $((SECONDS - t)) -lt 5 ] && [ $k != ok ] && sleep 10
  done
}
docker run --rm --platform linux/arm/v7 rr-java true || { echo "SKIPPED: this CPU cannot run armhf" | tee out/summary.txt; lscpu | grep "Model name"; exit 0; }
mkdir -p cls; docker run --rm --platform linux/arm/v7 -v "$PWD/.github/stress":/s:ro -v "$PWD/build":/build:ro -v "$PWD/cls":/cls rr-java \
  bash -c 'javac -nowarn -cp /build/out/Java/RobotRaconteur.jar:/build/test/out/Java/RobotRaconteurJavaTest.jar -d /cls $(find /s -name "*.java")' || exit 1
for k in $(seq "$N"); do one "$k" & done; wait
{ echo "copies=$N mode=$MODE"; cut -f2,3 out/results.tsv | sort | uniq -c; } | tee out/summary.txt
awk -F'\t' '{s+=$1; n+=$4} END {print "phase passes", n}' out/results.tsv | tee -a out/summary.txt
awk '{s+=$1} END {print "mean seconds", s/NR}' out/results.tsv
