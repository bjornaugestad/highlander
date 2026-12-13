#!/bin/sh
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
run() { cmd=$1; shift; "$BEEP_CLI_DIR/beep_$cmd" -p "$port" "$@"; }
add() { run post_add "$@"; }
get() { run post_get "$@"; }
update() { run post_update "$@"; }
delete() { run post_delete "$@"; }
list() { run post_list "$@"; }
fail() { echo "post_cli: $*" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

expect()
{
    wanted=$1
    shift
    actual=$("$@") || fail "command failed: $*"
    [ "$actual" = "$wanted" ] || fail "$*: wrong output '$actual'"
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
    [ -z "$actual" ] || fail "$*: unexpected stdout"
}
scan()
{
    after=0
    pages=0
    while :; do
        page=$(list "$@" "$after" 1) || fail 'list failed'
        [ -n "$page" ] || break
        [ "$(printf '%s\n' "$page" | wc -l)" -eq 1 ] || fail 'limit'
        [ "$page" != "$after" ] || fail 'cursor did not advance'
        printf '%s\n' "$page"
        after=$page
        pages=$((pages + 1))
        [ "$pages" -lt 100 ] || fail 'scan did not terminate'
    done
}
owner=$(run user_add post_owner 'Post Owner' post_owner@example.invalid 100)
a=$(run user_add post_author 'Post Author' post_author@example.invalid 101)
b=$(run user_add post_other 'Post Other' post_other@example.invalid 102)
s=$(run sub_add "$owner" 200 post_sub 'Posts' '')
t=$(run sub_add "$owner" 201 post_other_sub 'Other' '')
expect 0 run user_get "$a" posts
expect '' list by_sub "$s" 0 64
expect '' list by_user "$a" 0 64
p=$(add "$s" "$a" 300 'Title' '' 'Body')
q=$(add "$s" "$a" 301 'Other title' 'https://example.invalid' '')
r=$(add "$t" "$a" 302 'Third' '' '')
z=$(add "$s" "$b" 303 'Fourth' '' '')
expect 3 run user_get "$a" posts
expect 1 run user_get "$b" posts
expect 0 run user_get "$owner" posts
expect "$p" get "$p" id
expect "$a" get "$p" user_id
expect "$s" get "$p" sub_id
expect 300 get "$p" created
expect 'Title' get "$p" title
expect 'Body' get "$p" text
expect '' get "$p" url
for field in modified flags upvotes downvotes positive_moderations negative_moderations; do
    expect 0 get "$p" "$field"
done
expect '' update "$p" title 'New title' 400
expect '' update "$p" url 'https://example.invalid/new' 401
expect '' update "$p" text 'New body' 402
expect '' update "$p" flags 3 0
expect '' update "$p" flags 4 1
expect 'New title' get "$p" title
expect 'https://example.invalid/new' get "$p" url
expect 'New body' get "$p" text
expect 402 get "$p" modified
expect 300 get "$p" created
expect 6 get "$p" flags
expect_status 6 update "$p" flags 1 1
expect 6 get "$p" flags
max=$(printf '%01023d' 0)
expect '' update "$p" text "$max" 403
expect "$max" get "$p" text
expect_status 2 update "$p" text "${max}x" 404
expect 403 get "$p" modified
expect "$max" get "$p" text
expect_status 4 add 9223372036854775807 "$a" 0 x '' ''
expect_status 4 add "$s" 9223372036854775807 0 x '' ''
expect 3 run user_get "$a" posts
expect_status 4 update 9223372036854775807 title x 0
expect_status 4 delete 9223372036854775807
expect_status 7 run sub_delete "$s"
expect_status 7 run user_delete "$a"
expect 3 run user_get "$a" posts
expect 1 run user_get "$b" posts
expect_status 2 list by_sub "$s" 0 65
expect_status 2 list by_user "$a" -1 1
expect '' list by_user 9223372036854775807 0 64
scan by_sub "$s" >"$work/sub"
scan by_user "$a" >"$work/user"
printf '%s\n' "$p" "$q" "$z" | sort >"$work/expected"
sort "$work/sub" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong sub posts'
printf '%s\n' "$p" "$q" "$r" | sort >"$work/expected"
sort "$work/user" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong user posts'
list by_sub "$s" 0 64 >"$work/page"
cmp "$work/sub" "$work/page" || fail 'sub page ordering'
list by_user "$a" 0 64 >"$work/page"
cmp "$work/user" "$work/page" || fail 'user page ordering'
first=$(head -n 1 "$work/user")
expect '' delete "$first"
expect_status 4 delete "$first"
expect_status 4 get "$first" id
expect 2 run user_get "$a" posts
list by_user "$a" "$first" 64 >"$work/page"
tail -n +2 "$work/user" >"$work/expected"
cmp "$work/expected" "$work/page" || fail 'deleted user cursor'
scan by_sub "$s" >"$work/sub"
first=$(head -n 1 "$work/sub")
expect '' delete "$first"
list by_sub "$s" "$first" 64 >"$work/page"
tail -n +2 "$work/sub" >"$work/expected"
cmp "$work/expected" "$work/page" || fail 'deleted sub cursor'
# Remove all remaining posts and verify both author counters.
list by_user "$a" 0 64 >"$work/remaining"
for id in $(cat "$work/remaining"); do expect '' delete "$id"; done
list by_user "$b" 0 64 >"$work/remaining"
for id in $(cat "$work/remaining"); do expect '' delete "$id"; done
expect 0 run user_get "$a" posts
expect 0 run user_get "$b" posts
expect '' list by_sub "$s" 0 64
expect '' list by_sub "$t" 0 64
expect '' list by_user "$a" 0 64
expect '' list by_user "$b" 0 64
expect '' run sub_delete "$s"
expect '' run sub_delete "$t"
expect '' run user_delete "$a"
expect '' run user_delete "$b"
expect '' run user_delete "$owner"
echo 'post_cli: checks passed'
