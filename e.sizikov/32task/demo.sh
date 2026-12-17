#!/bin/sh
set -eu

cd "$(dirname "$0")"
for binary in server client1 client2; do
    if [ ! -f "$binary" ] || [ ! -x "$binary" ]; then
        printf 'error: run make first (%s missing)\n' "$binary" >&2
        exit 1
    fi
done

dir=$(mktemp -d /tmp/task-demo.XXXXXX)
sock=$dir/s
out=$dir/out.txt
server_pid=
client1_pid=
client2_pid=

cleanup() {
    for pid in "$client1_pid" "$client2_pid" "$server_pid"; do
        if [ -n "$pid" ]; then
            kill -TERM "$pid" 2>/dev/null || :
            wait "$pid" 2>/dev/null || :
        fi
    done
    rm -f "$sock" "$out"
    rmdir "$dir"
}
trap cleanup 0
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

monotonic_ms() {
    LC_ALL=C perl -MTime::HiRes=clock_gettime,CLOCK_MONOTONIC -e 'printf "%.0f\n", 1000 * clock_gettime(CLOCK_MONOTONIC)'
}

start_ms=$(monotonic_ms)
./server --demo "$sock" >"$out" &
server_pid=$!

while [ ! -S "$sock" ]; do
    sleep 0.05
done

./client1 "$sock" &
client1_pid=$!
./client2 "$sock" &
client2_pid=$!

wait "$client1_pid"; client1_pid=
wait "$client2_pid"; client2_pid=
wait "$server_pid";  server_pid=
end_ms=$(monotonic_ms)

digits=$(tr -cd '0-9' <"$out" | wc -c)
upper=$(tr -cd 'A-Z' <"$out" | wc -c)
lower=$(tr -cd 'a-z' <"$out" | wc -c)

printf 'Time: %d ms\n' "$((end_ms - start_ms))"
cat "$out"
printf '\n'    
