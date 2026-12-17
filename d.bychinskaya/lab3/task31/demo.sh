#!/usr/bin/env bash
set -euo pipefail

mode=${1:-both}
case "$mode" in
    sync|async|both) ;;
    *) printf 'Запуск: bash demo.sh [sync|async|both]\n' >&2; exit 1 ;;
esac

printf 'Два клиента одновременно отправляют по 100 строк из своих файлов.\n'
cd "$(dirname "$0")"
if [ ! -x ./client ] || { [ "$mode" != async ] && [ ! -x ./server ]; }; then
    printf 'Собираю lab31…\n'
    TMPDIR="$PWD" make </dev/null
fi
if [ "$mode" != sync ] && [ ! -x ../task32/server ]; then
    printf 'Собираю lab32…\n'
    (cd ../task32 && TMPDIR="$PWD" make </dev/null)
fi
export LC_ALL=C.UTF-8 # Сервер должен читать русские буквы из файлов.
awk_cmd=awk
if [ -x /usr/xpg4/bin/awk ]; then awk_cmd=/usr/xpg4/bin/awk; fi # На Solaris берём POSIX awk.

tmp=$(mktemp -d /tmp/lab31-demo.XXXXXX)
sock="$tmp/server.sock"
out="$tmp/server.out"
server_pid=

stop_server()
{
    if [ -n "$server_pid" ]; then
        kill "$server_pid" 2>/dev/null || :
        wait "$server_pid" 2>/dev/null || :
        server_pid=
    fi
}
trap 'stop_server; rm -f "$tmp/client1.txt" "$tmp/client2.txt" "$out"; rmdir "$tmp"' EXIT

# Закрываем ввод генераторов, чтобы они не ждали EOF от терминала.
"$awk_cmd" 'BEGIN { for (i = 0; i < 100; i++) print "ааа" }' </dev/null > "$tmp/client1.txt"
"$awk_cmd" 'BEGIN { for (i = 0; i < 100; i++) print "ббб" }' </dev/null > "$tmp/client2.txt"

send_file()
{
    {
        sed -n '1,50p' "$tmp/$1"
        sleep 1 # Пока один клиент ждёт, сервер может читать данные второго.
        sed -n '51,100p' "$tmp/$1"
    } | ./client "$sock"
}

run_demo()
{
    local first_pid second_pid attempt
    printf '\n%s\n' "$1"
    "$2" "$sock" > "$out" &
    server_pid=$!
    sleep 1 # Даём серверу открыть сокет.

    time { # Оба клиента запускаются в фоне до первого wait.
        send_file client1.txt &
        first_pid=$!
        send_file client2.txt &
        second_pid=$!
        wait "$first_pid"
        wait "$second_pid"
    }

    # Клиенты закончили отправку, сервер ещё может дочитывать сокеты.
    for attempt in 1 2 3 4 5; do
        if [ "$(wc -l < "$out")" -ge 200 ]; then break; fi
        sleep 1
    done
    cat "$out" # Показываем весь вывод в том порядке, в котором его напечатал сервер.
    if [ "$(wc -l < "$out")" -ne 200 ]; then
        printf 'Сервер не вывел ожидаемые 200 строк.\n' >&2
        return 1
    fi
    stop_server
}

TIMEFORMAT='Время отправки обоих клиентов: %3R с'
if [ "$mode" != async ]; then
    run_demo 'Синхронный вариант (31, poll)' ./server
fi
if [ "$mode" != sync ]; then
    run_demo 'Асинхронный вариант (32, SIGIO)' ../task32/server
fi
