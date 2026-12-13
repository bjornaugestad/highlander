#!/bin/sh
# Run twice, on either side of a clean daemon shutdown and restart.
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}" "${BEEP_TEST_DIR:?}" "${BEEP_TEST_PHASE:?}"
add() { "$BEEP_CLI_DIR/beep_user_add" -p "$port" "$@"; }
get() { "$BEEP_CLI_DIR/beep_user_get" -p "$port" "$@"; }
update() { "$BEEP_CLI_DIR/beep_user_update" -p "$port" "$@"; }
delete() { "$BEEP_CLI_DIR/beep_user_delete" -p "$port" "$@"; }
fail() { echo "user_persistence: $*" >&2; exit 1; }
expect()
{
    wanted=$1
    shift
    actual=$("$@") || fail "command failed: $*"
    [ "$actual" = "$wanted" ] || fail "$*: expected $wanted, got $actual"
}
missing()
{
    rc=0
    actual=$("$@" 2>"$BEEP_TEST_DIR/persistence.err") || rc=$?
    if [ "$rc" -ne 4 ] || [ -n "$actual" ]; then
        cat "$BEEP_TEST_DIR/persistence.err" >&2
        fail "$*: expected not found, got exit $rc"
    fi
}
state=$BEEP_TEST_DIR/persistence.ids
case $BEEP_TEST_PHASE in
    before)
        parent=$(add persist_parent 'Persist Parent' parent@example.invalid 101)
        child=$(add persist_child 'Persist Child' child@example.invalid 102 "$parent")
        gone=$(add persist_gone 'Persist Gone' gone@example.invalid 103)
        update "$child" nick 'Persist Updated'
        update "$child" flags 37 0
        update "$child" modpoints 12 987654
        update "$child" cannot_recommend_until 4567
        delete "$gone"
        printf '%s %s %s\n' "$parent" "$child" "$gone" >"$state"
        echo 'user_persistence: records written'
        ;;
    after)
        read -r parent child gone <"$state"
        expect "$parent" get name persist_parent id
        expect "$child" get name persist_child id
        expect "$child" get nick 'Persist Updated' id
        expect "$child" get email child@example.invalid id
        expect "$parent" get "$child" recommended_by_user
        expect 102 get "$child" created
        expect 37 get "$child" flags
        expect 12 get "$child" modpoints
        expect 987654 get "$child" modpoints_expire
        expect 4567 get "$child" cannot_recommend_until
        missing get nick 'Persist Child' id
        missing get "$gone" id
        missing get name persist_gone id
        missing get nick 'Persist Gone' id
        missing get email gone@example.invalid id
        new=$(add persist_gone 'Persist Gone' gone@example.invalid 104)
        [ "$new" -gt "$gone" ] || fail 'sequence did not persist'
        delete "$new"
        delete "$child"
        delete "$parent"
        echo 'user_persistence: restart checks passed'
        ;;
    *) fail 'unknown test phase';;
esac
