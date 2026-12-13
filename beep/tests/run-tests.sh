#!/bin/sh
# Run one or more test executables against a fresh beepdbd database.
# All executable paths must be absolute. --restart restarts the server
# on the same database. GNU coreutils timeout is used
# to bound the test runtime.
set -eu

if [ "$#" -lt 2 ]; then
    echo "Usage: $0 /path/beepdbd /path/test [test | --restart ...]" >&2
    exit 2
fi
server=$1
shift

# A collision fails at server startup, before any test connects.
port=${BEEP_TEST_PORT:-$((40000 + $$ % 20000))}
dbdir=$(mktemp -d)
pid=

stop_server()
{
    [ -n "$pid" ] || return 0
    status=0
    if kill -0 "$pid" 2>/dev/null; then
        kill -TERM "$pid" 2>/dev/null || :
        n=0
        while kill -0 "$pid" 2>/dev/null && [ "$n" -lt 150 ]; do
            sleep 0.1
            n=$((n + 1))
        done
        if kill -0 "$pid" 2>/dev/null; then
            echo "beepdbd: shutdown timed out" >&2
            kill -KILL "$pid" 2>/dev/null || :
            status=1
        fi
    fi
    wait "$pid" || status=$?
    pid=
    if [ "$status" -ne 0 ]; then
        echo "beepdbd: exit status $status" >&2
    fi
    return "$status"
}

cleanup()
{
    rc=$?
    trap - EXIT
    trap '' HUP INT TERM
    stop_server || { [ "$rc" -ne 0 ] || rc=1; }
    if [ "$rc" -ne 0 ]; then
        for log in "$dbdir"/server*.log; do
            [ ! -f "$log" ] || cat "$log" >&2
        done
    fi
    rm -rf -- "$dbdir" || { [ "$rc" -ne 0 ] || rc=1; }
    exit "$rc"
}
trap cleanup EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

start_server()
{
    (
        cd "$dbdir"
        exec "$server" -t -p "$port" >server.log 2>&1
    ) &
    pid=$!

    n=0
    while ! grep -qx 'beepdbd: ready' "$dbdir/server.log" 2>/dev/null; do
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "beepdbd: exited during startup" >&2
            exit 1
        fi
        if [ "$n" -ge 150 ]; then
            echo "beepdbd: startup timed out" >&2
            exit 1
        fi
        sleep 0.1
        n=$((n + 1))
    done
}

export BEEP_TEST_DIR="$dbdir"
export BEEP_TEST_PHASE=before
start_server
restart=0

for test in "$@"; do
    if ! kill -0 "$pid" 2>/dev/null; then
        echo "beepdbd: exited before test" >&2
        exit 1
    fi
    if [ "$test" = --restart ]; then
        stop_server
        restart=$((restart + 1))
        mv "$dbdir/server.log" "$dbdir/server-$restart.log"
        BEEP_TEST_PHASE=after
        start_server
    else
        timeout --kill-after=5s 60s "$test" -p "$port"
    fi
done

if ! kill -0 "$pid" 2>/dev/null; then
    echo "beepdbd: exited during tests" >&2
    exit 1
fi
