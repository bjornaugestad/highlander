#!/bin/sh
# Run against the disposable server created by run-tests.sh.
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?Set BEEP_CLI_DIR}"
run() {
    command=$1
    shift
    "$BEEP_CLI_DIR/beep_$command" -p "$port" "$@"
}

fail() { printf 'sub_cli: %s\n' "$*" >&2; exit 1; }
expect() {
    wanted=$1
    shift
    actual=$(run "$@") || fail "command failed: $*"
    [ "$actual" = "$wanted" ] || fail "$*: expected '$wanted', got '$actual'"
}
stderr=$(mktemp)
trap 'rm -f -- "$stderr"' EXIT
expect_status() {
    wanted=$1
    shift
    rc=0
    actual=$(run "$@" 2>"$stderr") || rc=$?
    if [ "$rc" -ne "$wanted" ]; then
        cat "$stderr" >&2
        fail "$*: expected exit $wanted, got $rc"
    fi
    [ -z "$actual" ] || fail "$*: unexpected stdout '$actual'"
}

creator=$(run user_add sub_creator sub_creator sub_creator@example.invalid 100)
a=$(run sub_add "$creator" 200 sub_alpha 'Alpha title' 'Alpha description')
b=$(run sub_add "$creator" 201 sub_beta '' '')
[ "$a" -gt 0 ] && [ "$b" -gt "$a" ] || fail 'invalid IDs'
expect "$a" sub_get name sub_alpha id
expect "$creator" sub_get "$a" creator_id
expect 200 sub_get "$a" created
expect sub_alpha sub_get "$a" name
expect 'Alpha title' sub_get "$a" title
expect 'Alpha description' sub_get "$a" description
expect 0 sub_get "$a" flags
expect '' sub_get "$b" title
expect '' sub_get "$b" description
expect_status 3 sub_add "$creator" 0 sub_alpha '' ''
expect_status 4 sub_add 9223372036854775807 0 sub_missing '' ''
expect_status 6 sub_add "$creator" 0 '' '' ''
expect_status 4 sub_get name sub_missing id
expect_status 4 sub_get 9223372036854775807 id
expect_status 7 user_delete "$creator"

expect '' sub_update "$a" name sub_renamed
expect '' sub_update "$a" name sub_renamed
expect '' sub_update "$a" title 'New title'
expect '' sub_update "$a" description 'New description'
expect '' sub_update "$a" flags 3 0
expect '' sub_update "$a" flags 4 1
expect "$a" sub_get name sub_renamed id
expect_status 4 sub_get name sub_alpha id
expect_status 3 sub_update "$a" name sub_beta
expect_status 6 sub_update "$a" name ''
expect_status 6 sub_update "$a" flags 1 1
expect_status 2 sub_update "$a" flags 4294967296 0
expect_status 4 sub_update 9223372036854775807 title missing
expect sub_renamed sub_get "$a" name
expect 'New title' sub_get "$a" title
expect 'New description' sub_get "$a" description
expect 6 sub_get "$a" flags
expect 200 sub_get "$a" created
expect "$creator" sub_get "$a" creator_id
c=$(run sub_add "$creator" 202 sub_alpha '' '')
[ "$c" -gt "$b" ] || fail 'old key not released'

expect '' sub_delete "$a"
expect_status 4 sub_get "$a" id
expect_status 4 sub_get name sub_renamed id
expect_status 4 sub_delete "$a"
expect_status 4 sub_update "$a" title gone
d=$(run sub_add "$creator" 203 sub_renamed '' '')
[ "$d" -gt "$c" ] || fail 'ID reused'
expect '' sub_delete "$b"
expect '' sub_delete "$c"
expect '' sub_delete "$d"
expect '' user_delete "$creator"
printf '%s\n' 'sub_cli: checks passed'
