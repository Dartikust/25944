#!/bin/sh
set -eu

case ${1:-} in
    31|32) task=z$1 ;;
    *) printf 'Usage: sh socket-demo.sh 31|32\n' >&2; exit 1 ;;
esac
cd "$(dirname "$0")"
(cd "$task" && make >&2)

directory=$(mktemp -d /tmp/zsocket.XXXXXX)
socket=$directory/s
log=$directory/log
server=
letters=
digits=

cleanup() {
    for process in "$letters" "$digits" "$server"; do
        if [ -n "$process" ]; then
            kill "$process" 2>/dev/null || :
            wait "$process" 2>/dev/null || :
        fi
    done
    if [ -f "$log" ]; then
        sed '/^Listening$/d' "$log" >&2
    fi
    rm -f "$socket" "$log"
    rmdir "$directory"
}
trap cleanup 0
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

: > "$log"
"./$task/server" -n 2 "$socket" 2>"$log" &
server=$!
for attempt in 1 2 3 4 5; do
    if grep -qx Listening "$log"; then
        break
    fi
    kill -0 "$server" 2>/dev/null || break
    sleep 1
done
if ! grep -qx Listening "$log"; then
    printf 'Server did not start\n' >&2
    exit 1
fi

send_lines() {
    for line do
        printf '%s\n' "$line"
        sleep 1
    done
}

send_lines aaaaa bbbbb ccccc | "./$task/client" "$socket" &
letters=$!
send_lines 11111 22222 33333 | "./$task/client" "$socket" &
digits=$!

wait "$letters"
letters=
wait "$digits"
digits=
wait "$server"
server=
