#!/usr/bin/env bash

set -eu

cd -- "$(dirname -- "$0")"

socket_path=./task32.sock
server_pid=
client_a_pid=
client_b_pid=

cleanup()
{
    for pid in "$client_a_pid" "$client_b_pid" "$server_pid"; do
        if [[ -n $pid ]]; then
            kill -TERM "$pid" 2>/dev/null || :
            wait "$pid" 2>/dev/null || :
        fi
    done
    rm -f "$socket_path"
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

./server --demo "$socket_path" &
server_pid=$!

./client --file demo_a.txt "$socket_path" 130 0 &
client_a_pid=$!

./client --file demo_b.txt "$socket_path" 160 50 &
client_b_pid=$!

wait "$client_a_pid"
client_a_pid=
wait "$client_b_pid"
client_b_pid=
wait "$server_pid"
server_pid=
