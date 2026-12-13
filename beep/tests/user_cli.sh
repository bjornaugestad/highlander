#!/bin/sh
# Exercise the CLI tools through the public database client API.
# Called by run-tests.sh with an already running disposable server.
set -eu

[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?Set BEEP_CLI_DIR to the build output directory}"

add() { "$BEEP_CLI_DIR/beep_user_add" -p "$port" "$@"; }
get() { "$BEEP_CLI_DIR/beep_user_get" -p "$port" "$@"; }
update() { "$BEEP_CLI_DIR/beep_user_update" -p "$port" "$@"; }
delete() { "$BEEP_CLI_DIR/beep_user_delete" -p "$port" "$@"; }

fail()
{
    printf '%s\n' "user_cli: $*" >&2
    exit 1
}

expect()
{
    wanted=$1
    shift
    actual=$("$@") || fail "command failed: $*"
    [ "$actual" = "$wanted" ] ||
        fail "$*: expected '$wanted', got '$actual'"
}

stderr=$(mktemp)
trap 'rm -f -- "$stderr"' EXIT

expect_status()
{
    wanted=$1
    shift
    rc=0
    actual=$("$@" 2>"$stderr") || rc=$?
    if [ "$rc" -ne "$wanted" ]; then
        cat "$stderr" >&2
        fail "$*: expected exit $wanted, got $rc"
    fi
    [ -z "$actual" ] || fail "$*: unexpected stdout: '$actual'"
}

alice=$(add cli_alice 'Alice Example' cli_alice@example.invalid 100)
bob=$(add cli_bob 'Bob Example' cli_bob@example.invalid 200 "$alice")
[ "$alice" -gt 0 ] && [ "$bob" -gt "$alice" ] || fail 'invalid IDs'
expect "$alice" get "$alice" id
expect 0 get "$alice" recommended_by_user
expect "$alice" get "$bob" recommended_by_user
expect 200 get "$bob" created
expect cli_bob get "$bob" name
expect 'Bob Example' get "$bob" nick
expect cli_bob@example.invalid get "$bob" email

for field in modified deleted flags cannot_log_in_until \
    cannot_post_until cannot_moderate_until cannot_metamoderate_until \
    cannot_recommend_until ghosted_until posts comments post_upvotes \
    post_downvotes comment_upvotes comment_downvotes moderations_fair \
    moderations_unfair metamoderations_agreed metamoderations_disagreed \
    modpoints_expire modpoints; do
    expect 0 get "$bob" "$field"
done

expect_status 3 add cli_alice duplicate cli_dup@example.invalid 0
expect_status 3 add cli_dup 'Alice Example' cli_dup@example.invalid 0
expect_status 3 add cli_dup duplicate cli_alice@example.invalid 0
expect_status 6 add '' empty cli_empty@example.invalid 0
expect_status 4 add cli_missing missing cli_missing@example.invalid 0 \
    9223372036854775807
expect_status 4 get 9223372036854775807 id
expect_status 2 get 0 id
expect_status 2 get 9223372036854775808 id
expect_status 2 update "$bob" flags -1 0
expect_status 2 update "$bob" modpoints 4294967296 0

expect '' update "$bob" name cli_bob2
expect '' update "$bob" nick 'Bob Updated'
expect '' update "$bob" email cli_bob2@example.invalid
expect '' update "$bob" flags 3 0
expect '' update "$bob" flags 4 1
expect '' update "$bob" modpoints 7 900
expect '' update "$bob" deleted 101
expect '' update "$bob" cannot_log_in_until 102
expect '' update "$bob" cannot_post_until 103
expect '' update "$bob" cannot_moderate_until 104
expect '' update "$bob" cannot_metamoderate_until 105
expect '' update "$bob" cannot_recommend_until 106
expect '' update "$bob" ghosted_until 107
expect cli_bob2 get "$bob" name
expect 'Bob Updated' get "$bob" nick
expect cli_bob2@example.invalid get "$bob" email
expect 6 get "$bob" flags
expect 7 get "$bob" modpoints
expect 900 get "$bob" modpoints_expire
expect 101 get "$bob" deleted
expect 102 get "$bob" cannot_log_in_until
expect 103 get "$bob" cannot_post_until
expect 104 get "$bob" cannot_moderate_until
expect 105 get "$bob" cannot_metamoderate_until
expect 106 get "$bob" cannot_recommend_until
expect 107 get "$bob" ghosted_until
expect 200 get "$bob" created
expect 0 get "$bob" modified
expect "$alice" get "$bob" recommended_by_user

# Old secondary keys must be reusable; failed updates must preserve new ones.
reused=$(add cli_bob 'Bob Example' cli_bob@example.invalid 300)
[ "$reused" -gt "$bob" ] || fail 'old keys not released'
expect_status 3 update "$bob" name cli_alice
expect_status 3 update "$bob" nick 'Alice Example'
expect_status 3 update "$bob" email cli_alice@example.invalid
expect_status 6 update "$bob" flags 1 1
expect_status 6 update "$bob" name ''
expect_status 4 update 9223372036854775807 flags 1 0
expect cli_bob2 get "$bob" name
expect 'Bob Updated' get "$bob" nick
expect cli_bob2@example.invalid get "$bob" email
expect 6 get "$bob" flags
expect '' update "$bob" deleted 0
expect 0 get "$bob" deleted
expect '' update "$bob" cannot_recommend_until 0
expect 0 get "$bob" cannot_recommend_until

# Independent clients can read the same record concurrently.
pids=
i=0
while [ "$i" -lt 8 ]; do
    (expect cli_bob2 get "$bob" name) &
    pids="$pids $!"
    i=$((i + 1))
done
rc=0
for pid in $pids; do
    wait "$pid" || rc=1
done
[ "$rc" -eq 0 ] || fail 'parallel reads failed'
# Secondary lookups must follow changes and respect unique keys.
expect "$alice" get name cli_alice id
expect "$alice" get nick 'Alice Example' id
expect "$alice" get email cli_alice@example.invalid id
expect "$bob" get name cli_bob2 id
expect "$bob" get nick 'Bob Updated' id
expect "$bob" get email cli_bob2@example.invalid id
expect "$reused" get name cli_bob id
expect "$reused" get nick 'Bob Example' id
expect "$reused" get email cli_bob@example.invalid id
expect_status 4 get name no_such_cli_user id
expect_status 4 get nick no_such_cli_nick id
expect_status 4 get email no_such_cli_email@example.invalid id
expect_status 6 get name '' id

# Alice is referenced by Bob. The rejected delete must roll back.
expect_status 7 delete "$alice"
expect "$alice" get name cli_alice id
expect "$alice" get "$bob" recommended_by_user
expect_status 4 delete 9223372036854775807
expect_status 2 delete 0

# Delete Bob first; all three unique keys must be released.
expect '' delete "$bob"
expect_status 4 get "$bob" id
expect_status 4 get name cli_bob2 id
expect_status 4 get nick 'Bob Updated' id
expect_status 4 get email cli_bob2@example.invalid id
expect_status 4 delete "$bob"
expect_status 4 update "$bob" flags 1 0
replacement=$(add cli_bob2 'Bob Updated' cli_bob2@example.invalid 400)
[ "$replacement" -gt "$bob" ] || fail 'deleted ID reused'
expect "$replacement" get name cli_bob2 id
expect '' delete "$alice"
expect_status 4 get "$alice" id
expect_status 4 get name cli_alice id
expect_status 4 get nick 'Alice Example' id
expect_status 4 get email cli_alice@example.invalid id
expect '' delete "$replacement"
expect '' delete "$reused"

printf '%s\n' 'user_cli: checks passed'
