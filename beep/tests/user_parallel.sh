#!/bin/sh
# Concurrent writers through the public database API, no raw DB access.
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
add() { "$BEEP_CLI_DIR/beep_user_add" -p "$port" "$@"; }
get() { "$BEEP_CLI_DIR/beep_user_get" -p "$port" "$@"; }
update() { "$BEEP_CLI_DIR/beep_user_update" -p "$port" "$@"; }
delete() { "$BEEP_CLI_DIR/beep_user_delete" -p "$port" "$@"; }
fail() { echo "user_parallel: $*" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

# Retry only explicitly reported EAGAIN, on a fresh connection.
# For these idempotent updates a retry cannot increment a counter twice.
set_bit()
{
    attempts=0
    while :; do
        rc=0
        update "$1" flags "$2" 0 >"$3.out" 2>"$3.err" || rc=$?
        [ "$rc" -ne 0 ] || return 0
        if [ "$rc" -ne 5 ] || [ "$attempts" -ge 10 ]; then
            cat "$3.err" >&2
            return "$rc"
        fi
        attempts=$((attempts + 1))
        sleep 0.05
    done
}

wait_all()
{
    rc=0
    for p in $pids; do
        wait "$p" || rc=1
    done
    [ "$rc" -eq 0 ] || fail 'parallel commands failed'
}

# Eight independent inserts, each with a separate TCP connection.
pids=
i=0
while [ "$i" -lt 8 ]; do
    (add "parallel_$i" "Parallel $i" "parallel_$i@example.invalid" 42 \
        >"$work/id.$i") &
    pids="$pids $!"
    i=$((i + 1))
done
wait_all
[ "$(cat "$work"/id.* | sort -u | wc -l)" -eq 8 ] ||
    fail 'duplicate assigned IDs'
i=0
while [ "$i" -lt 8 ]; do
    id=$(cat "$work/id.$i")
    [ "$id" -gt 0 ] || fail 'invalid assigned ID'
    [ "$(get name "parallel_$i" id)" = "$id" ] ||
        fail 'incorrect secondary lookup'
    i=$((i + 1))
done

# Eight writers set different bits in the same record. No bit may be lost.
id=$(cat "$work/id.0")
pids=
i=0
while [ "$i" -lt 8 ]; do
    (set_bit "$id" "$((1 << i))" "$work/bit.$i") &
    pids="$pids $!"
    i=$((i + 1))
done
wait_all
[ "$(get "$id" flags)" = 255 ] || fail 'lost flag update'

# Race for a unique key. Exactly one successful insertion is allowed.
pids=
i=0
while [ "$i" -lt 8 ]; do
    (
        rc=0
        add parallel_race "Race $i" "race_$i@example.invalid" 42 \
            >"$work/race.$i.out" 2>"$work/race.$i.err" || rc=$?
        printf '%s\n' "$rc" >"$work/race.$i.status"
    ) &
    pids="$pids $!"
    i=$((i + 1))
done
wait_all
wins=0
winner=
i=0
while [ "$i" -lt 8 ]; do
    rc=$(cat "$work/race.$i.status")
    case $rc in
        0) wins=$((wins + 1)); winner=$(cat "$work/race.$i.out");;
        3|5) [ ! -s "$work/race.$i.out" ] || fail 'failed add output';;
        *) cat "$work/race.$i.err" >&2; fail "unexpected exit $rc";;
    esac
    i=$((i + 1))
done
[ "$wins" -eq 1 ] || fail "expected one winner, got $wins"
[ "$(get name parallel_race id)" = "$winner" ] || fail 'wrong winner'
delete "$winner"
for f in "$work"/id.*; do
    delete "$(cat "$f")"
done
echo 'user_parallel: checks passed'
