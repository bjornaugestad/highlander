#!/bin/sh
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
run() { cmd=$1; shift; "$BEEP_CLI_DIR/beep_$cmd" -p "$port" "$@"; }
add() { run moderator_add "$@" 5; }
get() { run moderator_get "$@" created; }
permissions() { run moderator_get "$@" permissions; }
update() { run moderator_update "$@"; }
delete() { run moderator_delete "$@"; }
list() { run moderator_list "$@"; }
fail() { echo "moderator_cli: $*" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

expect()
{
    wanted=$1
    shift
    actual=$("$@") || fail "command failed: $*"
    [ "$actual" = "$wanted" ] ||
        fail "$*: expected '$wanted', got '$actual'"
}

expect_status()
{
    wanted=$1
    shift
    rc=0
    actual=$("$@" 2>"$work/stderr") || rc=$?
    if [ "$rc" -ne "$wanted" ]; then
        cat "$work/stderr" >&2
        fail "$*: expected exit $wanted, got $rc"
    fi
    [ -z "$actual" ] || fail "$*: unexpected stdout: '$actual'"
}

scan()
{
    after=0
    pages=0
    while :; do
        page=$(list "$@" "$after" 1) || fail 'list failed'
        [ -n "$page" ] || break
        [ "$(printf '%s\n' "$page" | wc -l)" -eq 1 ] ||
            fail 'page exceeds limit'
        [ "$page" != "$after" ] || fail 'cursor did not advance'
        printf '%s\n' "$page"
        after=$page
        pages=$((pages + 1))
        [ "$pages" -lt 100 ] || fail 'scan did not terminate'
    done
}

owner=$(run user_add moderator_owner 'Moderator Owner' \
    moderator_owner@example.invalid 100)
a=$(run user_add moderator_a 'Moderator A' moderator_a@example.invalid 101)
b=$(run user_add moderator_b 'Moderator B' moderator_b@example.invalid 102)
c=$(run user_add moderator_c 'Moderator C' moderator_c@example.invalid 103)
s=$(run sub_add "$owner" 200 moderator_sub 'Sub' 'Description')
t=$(run sub_add "$owner" 201 moderator_other 'Other' '')
u=$(run sub_add "$owner" 202 moderator_third 'Third' '')

expect '' list by_sub "$s" 0 64
expect '' list by_user "$a" 0 64
expect '' add "$s" "$a" 301
expect '' add "$s" "$b" 302
expect '' add "$s" "$c" 303
expect '' add "$t" "$a" 304
expect '' add "$u" "$a" 305
expect 301 get "$s" "$a"
expect 5 permissions "$s" "$a"
expect '' update "$s" "$a" 2 1
expect 6 permissions "$s" "$a"
expect 301 get "$s" "$a"
expect_status 6 update "$s" "$a" 2 2
expect 6 permissions "$s" "$a"
expect_status 4 update "$t" "$b" 1 0
expect_status 2 update "$s" "$a" 4294967296 0
expect '' update "$s" "$a" 2147483648 0
expect 2147483654 permissions "$s" "$a"
expect 5 permissions "$s" "$b"
expect 302 get "$s" "$b"
expect 304 get "$t" "$a"
expect_status 3 add "$s" "$a" 999
expect 301 get "$s" "$a"
expect 2147483654 permissions "$s" "$a"
expect_status 4 add 9223372036854775807 "$a" 0
expect_status 4 add "$s" 9223372036854775807 0
expect_status 4 get "$t" "$b"
expect_status 4 delete "$t" "$b"
expect_status 2 add 0 "$a" 0
expect_status 2 get "$s" 0
expect_status 2 list by_sub "$s" 0 0
expect_status 2 list by_user "$a" 0 65
expect_status 2 list by_user "$a" -1 1
expect '' list by_user 9223372036854775807 0 64
expect '' list by_sub 9223372036854775807 0 64

scan by_sub "$s" >"$work/sub"
scan by_user "$a" >"$work/user"
printf '%s\n' "$a" "$b" "$c" | sort >"$work/expected"
sort "$work/sub" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong moderators'
printf '%s\n' "$s" "$t" "$u" | sort >"$work/expected"
sort "$work/user" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong moderator relations'
list by_sub "$s" 0 64 >"$work/page"
cmp "$work/sub" "$work/page" || fail 'sub page ordering'
list by_user "$a" 0 64 >"$work/page"
cmp "$work/user" "$work/page" || fail 'user page ordering'

# Resume across a removed key, in both directions. Re-add afterwards.
first=$(head -n 1 "$work/sub")
expect '' delete "$s" "$first"
list by_sub "$s" "$first" 64 >"$work/page"
tail -n +2 "$work/sub" >"$work/expected"
cmp "$work/expected" "$work/page" || fail 'deleted sub cursor'
expect_status 4 get "$s" "$first"
expect '' add "$s" "$first" 401
expect 401 get "$s" "$first"
first=$(head -n 1 "$work/user")
expect '' delete "$first" "$a"
list by_user "$a" "$first" 64 >"$work/page"
tail -n +2 "$work/user" >"$work/expected"
cmp "$work/expected" "$work/page" || fail 'deleted user cursor'
expect '' add "$first" "$a" 402

# User CASCADE removes only that user's relations in both indexes.
expect '' run user_delete "$a"
expect '' list by_user "$a" 0 64
expect_status 4 get "$s" "$a"
expect '' list by_sub "$t" 0 64
expect '' list by_sub "$u" 0 64
list by_sub "$s" 0 64 >"$work/page"
printf '%s\n' "$b" "$c" | sort >"$work/expected"
sort "$work/page" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'user cascade'

# Sub CASCADE removes all moderator relations to it, but preserves others.
expect '' add "$t" "$b" 501
expect '' run sub_delete "$s"
expect '' list by_sub "$s" 0 64
expect_status 4 get "$s" "$b"
expect_status 4 get "$s" "$c"
expect "$t" list by_user "$b" 0 64
expect '' list by_user "$c" 0 64
expect 501 get "$t" "$b"
expect '' delete "$t" "$b"
expect_status 4 delete "$t" "$b"
expect '' list by_user "$b" 0 64
expect '' run sub_delete "$t"
expect '' run sub_delete "$u"
expect '' run user_delete "$b"
expect '' run user_delete "$c"
expect '' run user_delete "$owner"
echo 'moderator_cli: checks passed'
