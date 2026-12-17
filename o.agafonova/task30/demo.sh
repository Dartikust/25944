#!/usr/bin/env bash

set -eu

cd -- "$(dirname -- "$0")"

socket_path=./task30.sock
server_pid=

cleanup()
{
    if [[ -n $server_pid ]]; then
        kill -TERM "$server_pid" 2>/dev/null || :
        wait "$server_pid" 2>/dev/null || :
    fi
    rm -f "$socket_path"
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

./server "$socket_path" &
server_pid=$!

./client --demo "$socket_path" </dev/null
wait "$server_pid"
server_pid=
