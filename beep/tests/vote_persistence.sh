#!/bin/sh
# Run twice, on either side of a clean daemon shutdown and restart.
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}" "${BEEP_TEST_DIR:?}" "${BEEP_TEST_PHASE:?}"
run() { cmd=$1; shift; "$BEEP_CLI_DIR/beep_$cmd" -p "$port" "$@"; }
fail() { echo "vote_persistence: $*" >&2; exit 1; }
state=$BEEP_TEST_DIR/vote_persistence.ids

expect()
{
    wanted=$1
    shift
    actual=$("$@") || fail "command failed: $*"
    [ "$actual" = "$wanted" ] || fail "$*: expected '$wanted', got '$actual'"
}
expect_status()
{
    wanted=$1
    shift
    rc=0
    actual=$("$@" 2>"$BEEP_TEST_DIR/vote_persistence.err") || rc=$?
    if [ "$rc" -ne "$wanted" ] || [ -n "$actual" ]; then
        cat "$BEEP_TEST_DIR/vote_persistence.err" >&2
        fail "$*: expected exit $wanted, got $rc"
    fi
}
expect_list()
{
    expected=$1
    shift
    actual=$("$@") || fail "list failed: $*"
    [ "$(printf '%s\n' $expected | sort)" = \
      "$(printf '%s\n' $actual | sort)" ] || fail "$*: wrong list"
}
counts()
{
    expect "$3" run "$1"_get "$2" upvotes
    expect "$4" run "$1"_get "$2" downvotes
    expect 0 run "$1"_get "$2" positive_moderations
    expect 0 run "$1"_get "$2" negative_moderations
}
check_vote()
{
    expect "$4" run "$1"_vote_get "$2" "$3" created
    expect "$5" run "$1"_vote_get "$2" "$3" upvotes
    expect "$6" run "$1"_vote_get "$2" "$3" downvotes
}

check_records()
{
    check_vote post "$p" "$x" 10 0 1
    check_vote post "$p" "$y" 11 1 0
    check_vote post "$q" "$x" 12 1 0
    expect_status 4 run post_vote_get "$q" "$y" created
    check_vote comment "$c" "$x" 20 1 0
    check_vote comment "$c" "$y" 21 0 1
    check_vote comment "$d" "$x" 22 0 1
    expect_status 4 run comment_vote_get "$d" "$y" created
    expect_list "$x $y" run post_vote_list by_post "$p" 0 64
    expect "$x" run post_vote_list by_post "$q" 0 64
    expect_list "$p $q" run post_vote_list by_user "$x" 0 64
    expect "$p" run post_vote_list by_user "$y" 0 64
    expect_list "$x $y" run comment_vote_list by_comment "$c" 0 64
    expect "$x" run comment_vote_list by_comment "$d" 0 64
    expect_list "$c $d" run comment_vote_list by_user "$x" 0 64
    expect "$c" run comment_vote_list by_user "$y" 0 64
    counts post "$p" 1 1
    counts post "$q" 1 0
    counts comment "$c" 1 1
    counts comment "$d" 0 1
    expect 2 run user_get "$a" post_upvotes
    expect 1 run user_get "$a" post_downvotes
    expect 1 run user_get "$a" comment_upvotes
    expect 2 run user_get "$a" comment_downvotes
    expect 2 run user_get "$a" posts
    expect 2 run user_get "$a" comments
    for voter in "$x" "$y"; do
        for field in post_upvotes post_downvotes comment_upvotes comment_downvotes; do
            expect 0 run user_get "$voter" "$field"
        done
    done
}

case $BEEP_TEST_PHASE in
    before)
        a=$(run user_add vs_author 'VS Author' vs_author@example.invalid 100)
        x=$(run user_add vs_voter 'VS Voter' vs_voter@example.invalid 101)
        y=$(run user_add vs_second 'VS Second' vs_second@example.invalid 102)
        s=$(run sub_add "$a" 200 vs_sub 'Persistent votes' '')
        p=$(run post_add "$s" "$a" 300 'First' '' '')
        q=$(run post_add "$s" "$a" 301 'Second' '' '')
        c=$(run comment_add "$p" "$a" 0 302 'First comment')
        d=$(run comment_add "$q" "$a" 0 303 'Second comment')
        expect '' run post_vote_set "$p" "$x" 10 1 0
        expect '' run post_vote_set "$p" "$x" 99 0 1
        expect '' run post_vote_set "$p" "$y" 11 1 0
        expect '' run post_vote_set "$q" "$x" 12 1 0
        expect '' run post_vote_set "$q" "$y" 13 0 1
        expect '' run post_vote_delete "$q" "$y"
        expect '' run comment_vote_set "$c" "$x" 20 0 1
        expect '' run comment_vote_set "$c" "$x" 99 1 0
        expect '' run comment_vote_set "$c" "$y" 21 0 1
        expect '' run comment_vote_set "$d" "$x" 22 0 1
        expect '' run comment_vote_set "$d" "$y" 23 1 0
        expect '' run comment_vote_delete "$d" "$y"
        check_records
        printf '%s %s %s %s %s %s %s %s\n' \
            "$a" "$x" "$y" "$s" "$p" "$q" "$c" "$d" >"$state"
        echo 'vote_persistence: records written'
        ;;
    after)
        read -r a x y s p q c d <"$state"
        check_records
        # Foreign associations and rollback must still work after reopen.
        expect_status 7 run comment_delete "$c"
        expect_status 7 run user_delete "$x"
        check_records
        # Mutate restored records and verify the resulting counters.
        expect '' run post_vote_set "$p" "$x" 100 1 0
        check_vote post "$p" "$x" 10 1 0
        counts post "$p" 2 0
        expect 3 run user_get "$a" post_upvotes
        expect 0 run user_get "$a" post_downvotes
        expect '' run comment_vote_set "$c" "$x" 100 0 1
        check_vote comment "$c" "$x" 20 0 1
        counts comment "$c" 0 2
        expect 0 run user_get "$a" comment_upvotes
        expect 3 run user_get "$a" comment_downvotes
        expect '' run post_vote_set "$q" "$y" 101 0 1
        check_vote post "$q" "$y" 101 0 1
        expect '' run comment_vote_set "$d" "$y" 102 1 0
        check_vote comment "$d" "$y" 102 1 0
        expect_list "$p $q" run post_vote_list by_user "$y" 0 64
        expect_list "$c $d" run comment_vote_list by_user "$y" 0 64
        for voter in "$x" "$y"; do
            expect '' run post_vote_delete "$p" "$voter"
            expect '' run post_vote_delete "$q" "$voter"
            expect '' run comment_vote_delete "$c" "$voter"
            expect '' run comment_vote_delete "$d" "$voter"
            expect '' run post_vote_list by_user "$voter" 0 64
            expect '' run comment_vote_list by_user "$voter" 0 64
        done
        for id in "$c" "$d"; do
            counts comment "$id" 0 0
            expect '' run comment_vote_list by_comment "$id" 0 64
            expect '' run comment_delete "$id"
        done
        for id in "$p" "$q"; do
            counts post "$id" 0 0
            expect '' run post_vote_list by_post "$id" 0 64
            expect '' run post_delete "$id"
        done
        for field in posts comments post_upvotes post_downvotes \
            comment_upvotes comment_downvotes; do
            expect 0 run user_get "$a" "$field"
        done
        expect '' run sub_delete "$s"
        for id in "$x" "$y" "$a"; do expect '' run user_delete "$id"; done
        rm -f -- "$state"
        echo 'vote_persistence: restart checks passed'
        ;;
    *) fail 'unknown test phase';;
esac
