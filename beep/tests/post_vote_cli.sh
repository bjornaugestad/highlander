#!/bin/sh
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
run() { cmd=$1; shift; "$BEEP_CLI_DIR/beep_$cmd" -p "$port" "$@"; }
set_vote() { run post_vote_set "$@"; }
get() { run post_vote_get "$@"; }
delete() { run post_vote_delete "$@"; }
list() { run post_vote_list "$@"; }
fail() { echo "post_vote_cli: $*" >&2; exit 1; }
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
post_counts()
{
    expect "$2" run post_get "$1" upvotes
    expect "$3" run post_get "$1" downvotes
    expect 0 run post_get "$1" positive_moderations
    expect 0 run post_get "$1" negative_moderations
}
user_counts()
{
    expect "$2" run user_get "$1" post_upvotes
    expect "$3" run user_get "$1" post_downvotes
    expect 0 run user_get "$1" comment_upvotes
    expect 0 run user_get "$1" comment_downvotes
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
a=$(run user_add pv_author 'PV Author' pv_author@example.invalid 100)
b=$(run user_add pv_other 'PV Other' pv_other@example.invalid 101)
x=$(run user_add pv_voter 'PV Voter' pv_voter@example.invalid 102)
y=$(run user_add pv_second 'PV Second' pv_second@example.invalid 103)
s=$(run sub_add "$a" 200 pv_sub 'Votes' '')
p=$(run post_add "$s" "$a" 300 'First' '' 'Body')
q=$(run post_add "$s" "$a" 301 'Second' '' '')
r=$(run post_add "$s" "$b" 302 'Third' '' '')
missing=9223372036854775807
post_counts "$p" 0 0
user_counts "$a" 0 0
expect '' list by_post "$p" 0 64
expect_status 4 get "$p" "$x" created
expect_status 4 delete "$p" "$x"
expect_status 4 set_vote "$missing" "$x" 1 1 0
expect_status 4 set_vote "$p" "$missing" 1 1 0
expect_status 6 set_vote "$p" "$x" 1 0 0
expect_status 6 set_vote "$p" "$x" 1 1 1
expect_status 6 set_vote "$p" "$x" 1 -1 0
expect_status 6 set_vote "$p" "$x" 1 2 0
expect_status 2 set_vote "$p" "$x" 1 2147483648 0
post_counts "$p" 0 0
user_counts "$a" 0 0
expect '' set_vote "$p" "$x" 10 1 0
expect 10 get "$p" "$x" created
expect 1 get "$p" "$x" upvotes
expect 0 get "$p" "$x" downvotes
post_counts "$p" 1 0
user_counts "$a" 1 0
user_counts "$x" 0 0
expect '' set_vote "$p" "$x" 11 1 0
expect 10 get "$p" "$x" created
post_counts "$p" 1 0
expect '' set_vote "$p" "$x" 12 0 1
expect 10 get "$p" "$x" created
expect 0 get "$p" "$x" upvotes
expect 1 get "$p" "$x" downvotes
post_counts "$p" 0 1
user_counts "$a" 0 1
expect '' set_vote "$p" "$y" 20 1 0
expect '' set_vote "$p" "$a" 21 1 0
expect '' set_vote "$q" "$x" 22 1 0
expect '' set_vote "$r" "$x" 23 0 1
post_counts "$p" 2 1
post_counts "$q" 1 0
post_counts "$r" 0 1
user_counts "$a" 3 1
user_counts "$b" 0 1
user_counts "$x" 0 0
user_counts "$y" 0 0
expect_status 6 set_vote "$p" "$x" 99 0 0
expect 10 get "$p" "$x" created
expect 1 get "$p" "$x" downvotes
expect_status 7 run post_delete "$p"
expect_status 7 run user_delete "$x"
expect 2 run user_get "$a" posts
expect 1 run user_get "$b" posts
post_counts "$p" 2 1
user_counts "$a" 3 1
user_counts "$b" 0 1
expect 300 run post_get "$p" created
expect 0 run post_get "$p" modified
expect 'First' run post_get "$p" title
expect 'Body' run post_get "$p" text
expect_status 2 list by_post "$p" 0 65
expect_status 2 list by_user "$x" -1 1
expect '' list by_post "$missing" 0 64
expect '' list by_user "$missing" 0 64
scan by_post "$p" >"$work/post"
scan by_user "$x" >"$work/user"
printf '%s\n' "$a" "$x" "$y" | sort >"$work/expected"
sort "$work/post" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong post voters'
printf '%s\n' "$p" "$q" "$r" | sort >"$work/expected"
sort "$work/user" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong user votes'
list by_post "$p" 0 64 >"$work/page"
cmp "$work/post" "$work/page" || fail 'post page ordering'
list by_user "$x" 0 64 >"$work/page"
cmp "$work/user" "$work/page" || fail 'user page ordering'
first=$(head -n 1 "$work/post")
expect '' delete "$p" "$first"
expect_status 4 delete "$p" "$first"
list by_post "$p" "$first" 64 >"$work/page"
tail -n +2 "$work/post" >"$work/expected"
cmp "$work/expected" "$work/page" || fail 'deleted post cursor'
# Restore the relation to test the reverse cursor independently.
expect '' set_vote "$p" "$first" 50 0 1
expect 50 get "$p" "$first" created
first=$(head -n 1 "$work/user")
expect '' delete "$first" "$x"
list by_user "$x" "$first" 64 >"$work/page"
tail -n +2 "$work/user" >"$work/expected"
cmp "$work/expected" "$work/page" || fail 'deleted user cursor'
for id in "$p" "$q" "$r"; do
    voters=$(list by_post "$id" 0 64) || fail 'cleanup list failed'
    for voter in $voters; do expect '' delete "$id" "$voter"; done
    post_counts "$id" 0 0
    expect '' list by_post "$id" 0 64
done
for id in "$a" "$b" "$x" "$y"; do
    user_counts "$id" 0 0
    expect '' list by_user "$id" 0 64
done
for id in "$p" "$q" "$r"; do expect '' run post_delete "$id"; done
expect 0 run user_get "$a" posts
expect 0 run user_get "$b" posts
expect '' run sub_delete "$s"
for id in "$a" "$b" "$x" "$y"; do expect '' run user_delete "$id"; done
echo 'post_vote_cli: checks passed'
