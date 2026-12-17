#!/usr/bin/env bash

set -eu
cd "$(dirname "$0")"

lines=${1:-30}
case "$lines" in
    ''|*[!0-9]*) echo "Usage: $0 [number_of_lines]" >&2; exit 1;;
esac
if [ "$lines" -le 0 ]; then
    echo "Number of lines must be positive." >&2
    exit 1
fi

make >&2

if [ -e task32.sock ] || [ -L task32.sock ]; then
    echo "task32.sock already exists. Check running servers." >&2
    exit 1
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/lab32.XXXXXX")
server_pid=
x_pid=
y_pid=
x_writer=
y_writer=

cleanup() {
    for pid in "$x_writer" "$y_writer" "$x_pid" "$y_pid" "$server_pid"; do
        if [ -n "$pid" ]; then
            kill "$pid" 2>/dev/null || true
            wait "$pid" 2>/dev/null || true
        fi
    done
    rm -rf "$work"
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# X sends numbers. Y sends letters: a, b, ..., z, aa, ab, ...
awk -v n="$lines" 'BEGIN {for(i=1;i<=n;i++) print i}' > "$work/x.txt"
awk -v n="$lines" '
    function letters(i, word, alphabet) {
        alphabet = "abcdefghijklmnopqrstuvwxyz"
        word = ""
        while (i > 0) {
            i--
            word = substr(alphabet, i % 26 + 1, 1) word
            i = int(i / 26)
        }
        return word
    }
    BEGIN {for(i=1;i<=n;i++) print letters(i)}
' > "$work/y.txt"

mkfifo "$work/x.fifo" "$work/y.fifo"

printf '=== Lab32 (SIGIO): X = numbers, Y = letters ===\n'
./server 2 &
server_pid=$!

for i in 1 2 3 4 5; do
    if [ -S task32.sock ]; then break; fi
    if ! kill -0 "$server_pid" 2>/dev/null; then
        echo "Server failed to start." >&2
        exit 1
    fi
    sleep 1
done
if [ ! -S task32.sock ]; then
    echo "Server startup timed out." >&2
    exit 1
fi
sleep 1

# Both clients connect before either starts sending its messages.
LAB_READY_FILE="$work/x.ready" ./client X < "$work/x.fifo" &
x_pid=$!
exec 3>"$work/x.fifo"
LAB_READY_FILE="$work/y.ready" ./client Y < "$work/y.fifo" 3>&- &
y_pid=$!
exec 4>"$work/y.fifo"

for i in 1 2 3 4 5; do
    if [ -f "$work/x.ready" ] && [ -f "$work/y.ready" ]; then break; fi
    if ! kill -0 "$x_pid" 2>/dev/null || ! kill -0 "$y_pid" 2>/dev/null; then
        echo "Client failed to connect." >&2
        exit 1
    fi
    sleep 1
done
if [ ! -f "$work/x.ready" ] || [ ! -f "$work/y.ready" ]; then
    echo "Client startup timed out." >&2
    exit 1
fi

# Independent writers, no sleeps during the measured transfer.
cat "$work/x.txt" >&3 4>&- &
x_writer=$!
cat "$work/y.txt" >&4 3>&- &
y_writer=$!
exec 3>&- 4>&-

wait "$x_writer"
x_writer=
wait "$y_writer"
y_writer=
wait "$x_pid"
x_pid=
wait "$y_pid"
y_pid=
wait "$server_pid"
server_pid=