#!/bin/sh
# Run one or more test executables against a fresh beepdbd database.
# All executable paths must be absolute. GNU coreutils timeout is used
# to bound the test runtime.
set -eu

if [ "$#" -lt 2 ]; then
    echo "Usage: $0 /path/beepdbd /path/test [test ...]" >&2
    exit 2
fi
server=$1
shift

# A collision fails at server startup, before any test connects.
port=${BEEP_TEST_PORT:-$((40000 + $$ % 20000))}
dbdir=$(mktemp -d)
pid=

cleanup()
{
    rc=$?
    trap - EXIT
    trap '' HUP INT TERM

    if [ -n "$pid" ]; then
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
                [ "$rc" -ne 0 ] || rc=1
            fi
        fi
        if wait "$pid"; then
            :
        else
            status=$?
            echo "beepdbd: exit status $status" >&2
            [ "$rc" -ne 0 ] || rc=$status
        fi
    fi

    if [ "$rc" -ne 0 ] && [ -f "$dbdir/server.log" ]; then
        cat "$dbdir/server.log" >&2
    fi
    rm -rf -- "$dbdir" || { [ "$rc" -ne 0 ] || rc=1; }
    exit "$rc"
}
trap cleanup EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

(
    cd "$dbdir"
    exec "$server" -t -p "$port" >server.log 2>&1
) &
pid=$!

# Wait for our own server to report successful bind/listen and DB open.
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

for test in "$@"; do
    if ! kill -0 "$pid" 2>/dev/null; then
        echo "beepdbd: exited before test" >&2
        exit 1
    fi
    timeout --kill-after=5s 60s "$test" -p "$port"
done

if ! kill -0 "$pid" 2>/dev/null; then
    echo "beepdbd: exited during tests" >&2
    exit 1
fi
