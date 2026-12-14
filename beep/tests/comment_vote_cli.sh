#!/bin/sh
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
run() { cmd=$1; shift; "$BEEP_CLI_DIR/beep_$cmd" -p "$port" "$@"; }
set_vote() { run comment_vote_set "$@"; }
get() { run comment_vote_get "$@"; }
delete() { run comment_vote_delete "$@"; }
list() { run comment_vote_list "$@"; }
fail() { echo "comment_vote_cli: $*" >&2; exit 1; }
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
comment_counts()
{
    expect "$2" run comment_get "$1" upvotes
    expect "$3" run comment_get "$1" downvotes
    expect 0 run comment_get "$1" positive_moderations
    expect 0 run comment_get "$1" negative_moderations
}
user_counts()
{
    expect "$2" run user_get "$1" comment_upvotes
    expect "$3" run user_get "$1" comment_downvotes
    if [ "$1" = "$a" ]; then
        expect 1 run user_get "$1" post_upvotes
    else
        expect 0 run user_get "$1" post_upvotes
    fi
    expect 0 run user_get "$1" post_downvotes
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
a=$(run user_add cv_author 'CV Author' cv_author@example.invalid 100)
b=$(run user_add cv_other 'CV Other' cv_other@example.invalid 101)
x=$(run user_add cv_voter 'CV Voter' cv_voter@example.invalid 102)
y=$(run user_add cv_second 'CV Second' cv_second@example.invalid 103)
s=$(run sub_add "$a" 200 cv_sub 'Votes' '')
parent=$(run post_add "$s" "$a" 299 'Parent' '' '')
p=$(run comment_add "$parent" "$a" 0 300 'Body')
q=$(run comment_add "$parent" "$a" 0 301 'Second')
r=$(run comment_add "$parent" "$b" 0 302 'Third')
expect '' run post_vote_set "$parent" "$x" 1 1 0
missing=9223372036854775807
comment_counts "$p" 0 0
user_counts "$a" 0 0
expect '' list by_comment "$p" 0 64
expect_status 4 get "$p" "$x" created
expect_status 4 delete "$p" "$x"
expect_status 4 set_vote "$missing" "$x" 1 1 0
expect_status 4 set_vote "$p" "$missing" 1 1 0
expect_status 6 set_vote "$p" "$x" 1 0 0
expect_status 6 set_vote "$p" "$x" 1 1 1
expect_status 6 set_vote "$p" "$x" 1 -1 0
expect_status 6 set_vote "$p" "$x" 1 2 0
expect_status 2 set_vote "$p" "$x" 1 2147483648 0
comment_counts "$p" 0 0
user_counts "$a" 0 0
expect '' set_vote "$p" "$x" 10 1 0
expect 10 get "$p" "$x" created
expect 1 get "$p" "$x" upvotes
expect 0 get "$p" "$x" downvotes
comment_counts "$p" 1 0
user_counts "$a" 1 0
user_counts "$x" 0 0
expect '' set_vote "$p" "$x" 11 1 0
expect 10 get "$p" "$x" created
comment_counts "$p" 1 0
expect '' set_vote "$p" "$x" 12 0 1
expect 10 get "$p" "$x" created
expect 0 get "$p" "$x" upvotes
expect 1 get "$p" "$x" downvotes
comment_counts "$p" 0 1
user_counts "$a" 0 1
expect '' set_vote "$p" "$y" 20 1 0
expect '' set_vote "$p" "$a" 21 1 0
expect '' set_vote "$q" "$x" 22 1 0
expect '' set_vote "$r" "$x" 23 0 1
comment_counts "$p" 2 1
comment_counts "$q" 1 0
comment_counts "$r" 0 1
user_counts "$a" 3 1
user_counts "$b" 0 1
user_counts "$x" 0 0
user_counts "$y" 0 0
expect_status 6 set_vote "$p" "$x" 99 0 0
expect 10 get "$p" "$x" created
expect 1 get "$p" "$x" downvotes
expect_status 7 run comment_delete "$p"
expect_status 7 run user_delete "$y"
expect 2 run user_get "$a" comments
expect 1 run user_get "$b" comments
comment_counts "$p" 2 1
user_counts "$a" 3 1
user_counts "$b" 0 1
expect 300 run comment_get "$p" created
expect 0 run comment_get "$p" modified
expect 'Body' run comment_get "$p" text
expect "$parent" run comment_get "$p" post_id
expect 0 run comment_get "$p" parent_id
expect 1 run post_get "$parent" upvotes
expect 0 run post_get "$parent" downvotes
expect 1 run post_vote_get "$parent" "$x" upvotes
expect_status 2 list by_comment "$p" 0 65
expect_status 2 list by_user "$x" -1 1
expect '' list by_comment "$missing" 0 64
expect '' list by_user "$missing" 0 64
scan by_comment "$p" >"$work/comment"
scan by_user "$x" >"$work/user"
printf '%s\n' "$a" "$x" "$y" | sort >"$work/expected"
sort "$work/comment" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong comment voters'
printf '%s\n' "$p" "$q" "$r" | sort >"$work/expected"
sort "$work/user" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong user votes'
list by_comment "$p" 0 64 >"$work/page"
cmp "$work/comment" "$work/page" || fail 'comment page ordering'
list by_user "$x" 0 64 >"$work/page"
cmp "$work/user" "$work/page" || fail 'user page ordering'
first=$(head -n 1 "$work/comment")
expect '' delete "$p" "$first"
expect_status 4 delete "$p" "$first"
list by_comment "$p" "$first" 64 >"$work/page"
tail -n +2 "$work/comment" >"$work/expected"
cmp "$work/expected" "$work/page" || fail 'deleted comment cursor'
# Restore the relation to test the reverse cursor independently.
expect '' set_vote "$p" "$first" 50 0 1
expect 50 get "$p" "$first" created
first=$(head -n 1 "$work/user")
expect '' delete "$first" "$x"
list by_user "$x" "$first" 64 >"$work/page"
tail -n +2 "$work/user" >"$work/expected"
cmp "$work/expected" "$work/page" || fail 'deleted user cursor'
for id in "$p" "$q" "$r"; do
    voters=$(list by_comment "$id" 0 64) || fail 'cleanup list failed'
    for voter in $voters; do expect '' delete "$id" "$voter"; done
    comment_counts "$id" 0 0
    expect '' list by_comment "$id" 0 64
done
for id in "$a" "$b" "$x" "$y"; do
    user_counts "$id" 0 0
    expect '' list by_user "$id" 0 64
done
for id in "$p" "$q" "$r"; do expect '' run comment_delete "$id"; done
expect 0 run user_get "$a" comments
expect 0 run user_get "$b" comments
expect 1 run post_get "$parent" upvotes
expect 1 run user_get "$a" post_upvotes
expect '' run post_vote_delete "$parent" "$x"
expect 0 run user_get "$a" post_upvotes
expect '' run post_delete "$parent"
expect '' run sub_delete "$s"
for id in "$a" "$b" "$x" "$y"; do expect '' run user_delete "$id"; done
echo 'comment_vote_cli: checks passed'
