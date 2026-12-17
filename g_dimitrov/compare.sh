#!/usr/bin/env bash

set -eu
export LC_ALL=C

cd "$(dirname "$0")"

lines=${1:-10000}
case "$lines" in
    ''|*[!0-9]*) echo "Usage: $0 [lines_per_client]" >&2; exit 1;;
esac
if [ "$lines" -le 0 ]; then
    echo "The number of lines must be positive." >&2
    exit 1
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/labcompare.XXXXXX")
running_pid=
watchdog_pid=

cleanup() {
    if [ -n "$watchdog_pid" ]; then
        kill "$watchdog_pid" 2>/dev/null || true
        wait "$watchdog_pid" 2>/dev/null || true
    fi
    if [ -n "$running_pid" ]; then
        kill "$running_pid" 2>/dev/null || true
        wait "$running_pid" 2>/dev/null || true
    fi
    rm -rf "$work"
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

run_lab() {
    lab=$1
    method=$2

    echo "Running $lab ($method)..." >&2
    bash "$lab/demo.sh" "$lines" > "$work/$lab.log" &
    running_pid=$!

    # Stop a stuck demo instead of waiting indefinitely.
    (
        timer=
        trap 'if [ -n "$timer" ]; then kill "$timer" 2>/dev/null || true; fi; exit 0' TERM
        sleep 120 &
        timer=$!
        wait "$timer"
        echo "$lab: timed out." >&2
        kill "$running_pid" 2>/dev/null || true
    ) &
    watchdog_pid=$!

    status=0
    wait "$running_pid" || status=$?
    running_pid=
    kill "$watchdog_pid" 2>/dev/null || true
    wait "$watchdog_pid" 2>/dev/null || true
    watchdog_pid=

    if [ "$status" -ne 0 ]; then
        echo "$lab failed (exit code $status)." >&2
        tail -5 "$work/$lab.log" >&2
        return 1
    fi

    x=$(grep -c '^X: ' "$work/$lab.log" || true)
    y=$(grep -c '^Y: ' "$work/$lab.log" || true)
    if [ "$x" -ne "$lines" ] || [ "$y" -ne "$lines" ]; then
        echo "$lab: incorrect output count: X=$x, Y=$y." >&2
        return 1
    fi

    elapsed=$(sed -n "s/^$lab ($method) elapsed time: \([0-9][0-9.]*\) s$/\1/p" "$work/$lab.log")
    case "$elapsed" in
        ''|*[!0-9.]*)
            echo "$lab: elapsed time missing or invalid." >&2
            return 1;;
    esac

    printf '%s\n' "$elapsed"
}

time31=$(run_lab Lab31 poll)
time32=$(run_lab Lab32 SIGIO)

if command -v nawk >/dev/null 2>&1; then
    awk_cmd=nawk
else
    awk_cmd=awk
fi

printf '\nMessages per client: %s\n' "$lines"
printf 'Lab31 (poll):  %s s\n' "$time31"
printf 'Lab32 (SIGIO): %s s\n' "$time32"

"$awk_cmd" -v a="$time31" -v b="$time32" 'BEGIN {
    if (a == b) {
        print "Result: equal time at the measured precision."
    } else if (a < b) {
        printf "Lab31 is faster by %.6f s (%.2f%% less time).\n", b-a, (b-a)*100/b
    } else {
        printf "Lab32 is faster by %.6f s (%.2f%% less time).\n", a-b, (a-b)*100/a
    }
}'