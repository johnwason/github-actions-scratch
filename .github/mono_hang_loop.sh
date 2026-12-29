#!/bin/bash
# Repeat a C# test until a process stays alive after printing "Test completed", then dump its threads with gdb.
# Usage: mono_hang_loop.sh <workers> <seconds> <outdir> <command...>
workers=$1; seconds=$2; out=$(mkdir -p "$3" && realpath "$3"); shift 3
max_dumps=${MAX_DUMPS:-3}
stop_after=${STOP_AFTER:-$max_dumps} # hangs; more than max_dumps to keep counting without a dump
work=$(mktemp -d); mkdir -p "$work/hung"

dump() { # <pid> <name>
    local pid=$1 d="$out/$2"
    mkdir -p "$d"
    for t in /proc/"$pid"/task/*; do
        echo "$(basename "$t") $(cat "$t/comm") $(grep State "$t/status") wchan=$(cat "$t/wchan" 2>/dev/null)"
    done > "$d/tasks.txt" 2>&1
    for n in 1 2; do
        timeout 400 gdb -p "$pid" -batch -iex "set debuginfod enabled on" -ex "set pagination off" \
            -ex "info threads" -ex "thread apply all bt" -ex "info sharedlibrary" > "$d/bt$n.txt" 2>&1
        sleep 5
    done
    # One core is enough. The managed stacks come last: SIGQUIT changes the state of the process
    if mkdir "$out/core_taken" 2>/dev/null; then
        timeout 200 gcore -o "$d/core" "$pid" > "$d/gcore.txt" 2>&1; gzip -1 "$d"/core.* 2>/dev/null
    fi
    kill -QUIT "$pid"; sleep 5
    cp "$work/$2.log" "$d/output.txt"
    kill -KILL "$pid" 2>/dev/null
}

worker() {
    local i=0 name pid start done_at now rc
    while [ $SECONDS -lt "$seconds" ] && [ "$(ls "$work/hung" | wc -l)" -lt "$stop_after" ]; do
        i=$((i + 1)); name="w$1_$i"
        "${@:2}" > "$work/$name.log" 2>&1 &
        pid=$!; start=$SECONDS; done_at=
        while kill -0 $pid 2>/dev/null; do
            now=$SECONDS
            [ -z "$done_at" ] && grep -qs "Test completed" "$work/$name.log" && done_at=$now
            if { [ -n "$done_at" ] && [ $((now - done_at)) -ge 15 ]; } || [ $((now - start)) -ge 120 ]; then
                kind=hang_before_end; [ -n "$done_at" ] && kind=hang_at_exit
                echo "$(date -u +%T) $name pid $pid: $kind"
                echo $kind >> "$work/results"
                if mkdir "$work/hung/$name" 2>/dev/null && [ "$(ls "$work/hung" | wc -l)" -le "$max_dumps" ]; then
                    dump $pid "$name"
                fi
                kill -KILL $pid 2>/dev/null
                wait $pid 2>/dev/null
                continue 2
            fi
            sleep 0.1
        done
        wait $pid; rc=$?
        echo "exit_$rc" >> "$work/results"
        if [ $rc != 0 ]; then cp "$work/$name.log" "$out/$name.rc$rc.txt"; fi
        rm -f "$work/$name.log"
    done
}

for k in $(seq "$workers"); do worker "$k" "$@" & done
wait
rmdir "$out/core_taken" 2>/dev/null
{ echo "workers=$workers seconds=$SECONDS"; sort "$work/results" | uniq -c; } | tee "$out/summary.txt"
