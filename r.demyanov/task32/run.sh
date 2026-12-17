#!/bin/sh
set -eu

benchmark=no
if [ "${1:-}" = --benchmark ]; then
    benchmark=yes
    shift
fi
case ${1:-2000} in
    *[!0-9]*|0|'') echo "Usage: $0 [--benchmark] [positive repetition count]" >&2; exit 2 ;;
esac
if [ "$#" -gt 1 ] || ! [ "${1:-2000}" -gt 0 ] 2>/dev/null; then
    echo "Usage: $0 [--benchmark] [positive repetition count]" >&2
    exit 2
fi
repetitions=${1:-2000}
source_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
temp_dir=$(CDPATH= cd -- "${TMPDIR:-/tmp}" && pwd)
scratch=$(mktemp -d "$temp_dir/task32.XXXXXXXX")
server_pid=
letters_pid=
digits_pid=

cleanup()
{
    for pid in "$server_pid" "$letters_pid" "$digits_pid"; do
        if [ -n "$pid" ]; then
            kill "$pid" 2>/dev/null || :
            wait "$pid" 2>/dev/null || :
        fi
    done
    cd / || return 1
    rm -rf -- "$scratch"
}
trap cleanup 0
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

case $(uname -s) in
    SunOS)
        "${CC:-gcc}" -std=gnu99 -O2 -Wall -Wextra -D_REENTRANT "$source_dir/server.c" \
            -o "$scratch/server" -lsocket -lnsl -lrt -lpthread
        set -- -lsocket -lnsl
        ;;
    Linux)
        "${CC:-gcc}" -std=gnu99 -O2 -Wall -Wextra -pthread "$source_dir/server.c" \
            -o "$scratch/server" -lrt
        set --
        ;;
    Darwin)
        echo "Socket aio_read is unavailable on macOS. Run task32 on illumos or Linux." >&2
        exit 1
        ;;
    *)
        "${CC:-gcc}" -std=gnu99 -O2 -Wall -Wextra -pthread "$source_dir/server.c" \
            -o "$scratch/server"
        set --
        ;;
esac
"${CC:-gcc}" -std=gnu99 -O2 -Wall -Wextra "$source_dir/client.c" -o "$scratch/client" "$@"

cd "$scratch"
generate_text()
{
    remaining=$repetitions
    while [ "$remaining" -gt 0 ]; do
        printf '%s' "$1"
        remaining=$((remaining - 1))
    done
    printf '\n'
}
generate_text aBcDeFgHiJkLmNoPqRsTuVwXyZ > letters.txt
generate_text 01234567890123456789012345 > digits.txt

report=server.log
if [ "$benchmark" = yes ]; then
    ./server --benchmark >/dev/null 2>"$report" &
else
    ./server 2>"$report" &
fi
server_pid=$!

wait_for_log()
{
    pattern=$1
    count=$2
    retries=0
    while [ "$(grep -c "$pattern" "$report" || :)" -lt "$count" ]; do
        if ! kill -0 "$server_pid" 2>/dev/null || [ "$retries" -ge 10 ]; then
            cat "$report" >&2
            printf 'Timed out or server exited while waiting for: %s\n' "$pattern" >&2
            return 1
        fi
        sleep 1
        retries=$((retries + 1))
    done
}

wait_for_log '^Server ready' 1
mkfifo letters digits
./client < letters &
letters_pid=$!
./client < digits &
digits_pid=$!
exec 3> letters
exec 4> digits
wait_for_log '^Client .* connected$' 2
cat letters.txt >&3 4>&- &
letters_input=$!
cat digits.txt >&4 3>&- &
digits_input=$!
exec 3>&- 4>&-

wait "$letters_input"
wait "$digits_input"
wait "$letters_pid"
letters_pid=
wait "$digits_pid"
digits_pid=
wait_for_log '^AIO elapsed:' 1
cat "$report" >&2
