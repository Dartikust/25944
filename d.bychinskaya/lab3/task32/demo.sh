#!/bin/bash
set -euo pipefail

project=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
make -s -C "$project" server client

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

send_messages() {
    local i
    for i in 1 2 3 4; do
        printf 'message %s\n' "$i"
        sleep 0.25
    done
}

demo() (
    local mode=$1 output server first second deadline
    cd "$work"
    output="$project/out-$mode.txt"
    : > "$output"
    printf '\n--- %s ---\n' "$mode"

    "$project/server" > >(tee "$output") &
    server=$!
    trap 'kill "$server" 2>/dev/null || true; wait "$server" 2>/dev/null || true' EXIT

    TIMEFORMAT="$mode real %3R s"
    time if [[ $mode == sync ]]; then
        send_messages | "$project/client"
        send_messages | "$project/client"
    else
        send_messages | "$project/client" &
        first=$!
        send_messages | "$project/client" &
        second=$!
        wait "$first"
        wait "$second"
    fi

    deadline=$((SECONDS + 3))
    until (( $(wc -l < "$output") >= 8 )); do
        if (( SECONDS >= deadline )); then
            printf '%s: expected 8 lines from the server\n' "$mode" >&2
            exit 1
        fi
        sleep 0.05
    done
)

demo sync
demo async
