#!/bin/sh
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
run() { cmd=$1; shift; "$BEEP_CLI_DIR/beep_$cmd" -p "$port" "$@"; }
add() { run comment_add "$@"; }
get() { run comment_get "$@"; }
update() { run comment_update "$@"; }
delete() { run comment_delete "$@"; }
list() { run comment_list "$@"; }
fail() { echo "comment_cli: $*" >&2; exit 1; }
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
owner=$(run user_add comment_owner 'Comment Owner' comment_owner@example.invalid 100)
a=$(run user_add comment_author 'Comment Author' comment_author@example.invalid 101)
b=$(run user_add comment_other 'Comment Other' comment_other@example.invalid 102)
s=$(run sub_add "$owner" 200 comment_sub 'Comments' '')
p=$(run post_add "$s" "$owner" 300 'Post' '' '')
q=$(run post_add "$s" "$owner" 301 'Other post' '' '')
expect 0 run user_get "$a" comments
expect '' list by_post "$p" 0 64
x=$(add "$p" "$a" 0 400 'Root')
y=$(add "$p" "$b" "$x" 401 'Reply')
z=$(add "$p" "$a" "$x" 402 'Another reply')
w=$(add "$p" "$a" "$y" 403 'Nested reply')
v=$(add "$q" "$b" 0 404 'Other root')
expect 3 run user_get "$a" comments
expect 2 run user_get "$b" comments
expect 2 run user_get "$owner" posts
expect "$p" get "$x" post_id
expect "$a" get "$x" user_id
expect 0 get "$x" parent_id
expect "$x" get "$y" parent_id
expect "$y" get "$w" parent_id
expect 400 get "$x" created
expect Root get "$x" text
for field in modified flags upvotes downvotes positive_moderations negative_moderations; do
    expect 0 get "$x" "$field"
done
expect '' update "$x" text 'Edited' 500
expect '' update "$x" flags 3 0
expect '' update "$x" flags 4 1
expect Edited get "$x" text
expect 500 get "$x" modified
expect 6 get "$x" flags
expect_status 6 update "$x" flags 1 1
expect 6 get "$x" flags
max=$(printf '%01023d' 0)
expect '' update "$x" text "$max" 501
expect "$max" get "$x" text
expect_status 2 update "$x" text "${max}x" 502
expect 501 get "$x" modified
# Cross-post parents and missing references must not create records.
expect_status 6 add "$q" "$a" "$x" 600 'Cross post'
expect_status 4 add "$p" "$a" 9223372036854775807 600 missing
expect_status 4 add 9223372036854775807 "$a" 0 600 missing
expect_status 4 add "$p" 9223372036854775807 0 600 missing
expect_status 2 add "$p" "$a" -1 600 invalid
expect 3 run user_get "$a" comments
expect_status 4 get 9223372036854775807 id
expect_status 4 delete 9223372036854775807
expect_status 4 update 9223372036854775807 text x 0
# Restricted deletes must roll back counters as well as records.
expect_status 7 delete "$x"
expect_status 7 delete "$y"
expect_status 7 run post_delete "$p"
expect_status 7 run user_delete "$a"
expect 3 run user_get "$a" comments
expect 2 run user_get "$b" comments
expect 2 run user_get "$owner" posts
expect "$max" get "$x" text
expect_status 2 list by_parent "$x" 0 65
expect_status 2 list by_post "$p" -1 1
expect '' list by_parent 9223372036854775807 0 64
scan by_post "$p" >"$work/post"
scan by_user "$a" >"$work/user"
scan by_parent "$x" >"$work/parent"
printf '%s\n' "$x" "$y" "$z" "$w" | sort >"$work/expected"
sort "$work/post" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong post comments'
printf '%s\n' "$x" "$z" "$w" | sort >"$work/expected"
sort "$work/user" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong user comments'
printf '%s\n' "$y" "$z" | sort >"$work/expected"
sort "$work/parent" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong replies'
expect "$w" list by_parent "$y" 0 64
expect "$v" list by_post "$q" 0 64
# A deleted continuation key must remain usable in all three indexes.
expect '' delete "$w"
expect 2 run user_get "$a" comments
for mode in post user; do
    if [ "$mode" = post ]; then key=$p; else key=$a; fi
    awk -v id="$w" 'seen { print } $0 == id { seen=1 }' \
        "$work/$mode" >"$work/expected"
    list "by_$mode" "$key" "$w" 64 >"$work/page"
    cmp "$work/expected" "$work/page" || fail 'deleted cursor'
done
expect '' list by_parent "$y" 0 64
first=$(head -n 1 "$work/parent")
if [ "$first" = "$y" ]; then other=$z; else other=$y; fi
expect '' delete "$first"
expect "$other" list by_parent "$x" "$first" 64
expect_status 4 get "$first" id
expect_status 4 delete "$first"
expect '' delete "$other"
expect '' list by_parent "$x" 0 64
expect 1 run user_get "$a" comments
expect 1 run user_get "$b" comments
expect '' delete "$x"
expect 0 run user_get "$a" comments
expect '' list by_post "$p" 0 64
expect '' run post_delete "$p"
expect 1 run user_get "$owner" posts
expect '' delete "$v"
expect 0 run user_get "$b" comments
expect '' run post_delete "$q"
expect 0 run user_get "$owner" posts
expect '' run sub_delete "$s"
expect '' run user_delete "$a"
expect '' run user_delete "$b"
expect '' run user_delete "$owner"
echo 'comment_cli: checks passed'
