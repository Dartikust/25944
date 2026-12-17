#!/bin/bash

set -e

M=${M:-100}
N=$((2 * M + 1))

rm -f x.txt y.txt out.txt
for ((i = 1; i <= M; i++)); do
  printf 'xxxx message %d\n' "$i" >> x.txt
  printf 'yyyy message %d\n' "$i" >> y.txt
done

run_demo() (
  local mode=$1
  local server_pid first_pid second_pid deadline

  ./server > out.txt &
  server_pid=$!
  trap 'kill "$server_pid" 2>/dev/null || true; wait "$server_pid" 2>/dev/null || true' EXIT
  sleep 1

  TIMEFORMAT="$mode real %3R s"
  time {
    if [[ $mode == sync ]]; then
      ./client < x.txt
      ./client < y.txt
    else
      ./client < x.txt &
      first_pid=$!
      ./client < y.txt &
      second_pid=$!
      wait "$first_pid"
      wait "$second_pid"
    fi

    deadline=$((SECONDS + 10))
    while [ "$(wc -l < out.txt)" -lt "$N" ]; do
      if ((SECONDS >= deadline)); then
        printf '%s: expected %d lines in out.txt\n' "$mode" "$N" >&2
        exit 1
      fi
    done
  }
)

run_demo sync
run_demo async

