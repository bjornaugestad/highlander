#!/bin/sh
# Concurrent writers through the public database API.
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
run() { cmd=$1; shift; "$BEEP_CLI_DIR/beep_$cmd" -p "$port" "$@"; }
fail() { echo "vote_parallel: $*" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

expect()
{
    wanted=$1
    shift
    actual=$("$@") || fail "command failed: $*"
    [ "$actual" = "$wanted" ] || fail "$*: expected '$wanted', got '$actual'"
}
expect_missing()
{
    rc=0
    actual=$("$@" 2>"$work/missing.err") || rc=$?
    [ "$rc" -eq 4 ] && [ -z "$actual" ] || {
        cat "$work/missing.err" >&2
        fail "$*: expected ENOENT, got exit $rc"
    }
}
expect_list()
{
    expected=$1
    shift
    actual=$("$@") || fail "list failed: $*"
    [ "$(printf '%s\n' $expected | sort)" = \
      "$(printf '%s\n' $actual | sort)" ] || fail "$*: wrong list"
}

# Follow user_parallel.sh: retry only CLI_RETRY, on a fresh connection.
# A missing vote or a transport/other error is not a retry outcome.
retry()
{
    log=$1
    shift
    attempts=0
    while :; do
        rc=0
        run "$@" >"$log.out" 2>"$log.err" || rc=$?
        if [ "$rc" -eq 0 ]; then
            [ ! -s "$log.out" ] || fail "$*: unexpected stdout"
            return 0
        fi
        if [ "$rc" -ne 5 ] || [ "$attempts" -ge 10 ]; then
            cat "$log.err" >&2
            fail "$*: exit $rc after $attempts retries"
        fi
        attempts=$((attempts + 1))
        sleep 0.05
    done
}

# Release each batch together. Every operation uses its own connection.
batch=0
begin_batch()
{
    batch=$((batch + 1))
    pids=
    job=0
    gate=$work/gate.$batch
}
launch()
{
    job=$((job + 1))
    (
        while [ ! -f "$gate" ]; do sleep 0.01; done
        retry "$work/job.$batch.$job" "$@"
    ) &
    pids="$pids $!"
}
wait_batch()
{
    : >"$gate"
    failed=0
    for pid in $pids; do
        wait "$pid" || failed=1
    done
    [ "$failed" -eq 0 ] || fail "parallel batch $batch failed"
}

counts()
{
    expect "$3" run "$1"_get "$2" upvotes
    expect "$4" run "$1"_get "$2" downvotes
    expect 0 run "$1"_get "$2" positive_moderations
    expect 0 run "$1"_get "$2" negative_moderations
}
user_counts()
{
    expect "$2" run user_get "$1" post_upvotes
    expect "$3" run user_get "$1" post_downvotes
    expect "$4" run user_get "$1" comment_upvotes
    expect "$5" run user_get "$1" comment_downvotes
}
check_vote()
{
    expect "$4" run "$1"_vote_get "$2" "$3" created
    expect "$5" run "$1"_vote_get "$2" "$3" upvotes
    expect "$6" run "$1"_vote_get "$2" "$3" downvotes
}

a=$(run user_add vp_author 'VP Author' vp_author@example.invalid 100)
s=$(run sub_add "$a" 200 vp_sub 'Parallel votes' '')
p=$(run post_add "$s" "$a" 300 'First' '' '')
q=$(run post_add "$s" "$a" 301 'Second' '' '')
c=$(run comment_add "$p" "$a" 0 302 'First comment')
d=$(run comment_add "$q" "$a" 0 303 'Second comment')
expect '' run user_update "$a" flags 37 0
expect '' run user_update "$a" modpoints 12 987654
voters=
i=1
while [ "$i" -le 8 ]; do
    voter=$(run user_add "vp_voter_$i" "VP Voter $i" \
        "vp_voter_$i@example.invalid" 101)
    voters="$voters $voter"
    i=$((i + 1))
done
set -- $voters
first=$1

# Eight inserts contending for the same Post, then the same Comment.
begin_batch
for voter in $voters; do launch post_vote_set "$p" "$voter" 10 1 0; done
wait_batch
begin_batch
for voter in $voters; do launch comment_vote_set "$c" "$voter" 11 0 1; done
wait_batch
counts post "$p" 8 0
counts comment "$c" 0 8
user_counts "$a" 8 0 0 8
expect_list "$voters" run post_vote_list by_post "$p" 0 64
expect_list "$voters" run comment_vote_list by_comment "$c" 0 64

# Mixed Post/Comment inserts on different targets sharing one author.
begin_batch
for voter in $voters; do
    launch post_vote_set "$q" "$voter" 20 0 1
    launch comment_vote_set "$d" "$voter" 21 1 0
done
wait_batch
counts post "$p" 8 0
counts post "$q" 0 8
counts comment "$c" 0 8
counts comment "$d" 8 0
user_counts "$a" 8 8 8 8

# Half the voters reverse their first votes, half remove them.
# Different pairs make the expected result independent of scheduling.
keepers=
i=0
begin_batch
for voter in $voters; do
    if [ "$((i % 2))" -eq 0 ]; then
        launch post_vote_set "$p" "$voter" 30 0 1
        launch comment_vote_set "$c" "$voter" 31 1 0
        keepers="$keepers $voter"
    else
        launch post_vote_delete "$p" "$voter"
        launch comment_vote_delete "$c" "$voter"
    fi
    i=$((i + 1))
done
wait_batch
counts post "$p" 0 4
counts post "$q" 0 8
counts comment "$c" 4 0
counts comment "$d" 8 0
user_counts "$a" 0 12 12 0
expect_list "$keepers" run post_vote_list by_post "$p" 0 64
expect_list "$keepers" run comment_vote_list by_comment "$c" 0 64
expect_list "$voters" run post_vote_list by_post "$q" 0 64
expect_list "$voters" run comment_vote_list by_comment "$d" 0 64
for voter in $voters; do
    check_vote post "$q" "$voter" 20 0 1
    check_vote comment "$d" "$voter" 21 1 0
    case " $keepers " in
        *" $voter "*)
            check_vote post "$p" "$voter" 10 0 1
            check_vote comment "$c" "$voter" 11 1 0
            expect_list "$p $q" run post_vote_list by_user "$voter" 0 64
            expect_list "$c $d" run comment_vote_list by_user "$voter" 0 64
            ;;
        *)
            expect_missing run post_vote_get "$p" "$voter" created
            expect_missing run comment_vote_get "$c" "$voter" created
            expect "$q" run post_vote_list by_user "$voter" 0 64
            expect "$d" run comment_vote_list by_user "$voter" 0 64
            ;;
    esac
    user_counts "$voter" 0 0 0 0
done

# Race set and delete on the same pair. Both operations must succeed.
# If set wins first, no record remains; otherwise set inserts anew.
begin_batch
launch post_vote_set "$p" "$first" 40 1 0
launch post_vote_delete "$p" "$first"
launch comment_vote_set "$c" "$first" 41 0 1
launch comment_vote_delete "$c" "$first"
wait_batch

# Check either valid serialization, including the creation timestamp.
# The remaining three keepers have not changed.
race_result()
{
    rc=0
    actual=$(run "$1"_vote_get "$2" "$first" created \
        2>"$work/race.err") || rc=$?
    case $rc in
        0) [ "$actual" = "$3" ] || fail 'wrong recreated timestamp'
           check_vote "$1" "$2" "$first" "$3" "$4" "$5"
           printf '1\n';;
        4) [ -z "$actual" ] || fail 'missing vote produced output'
           printf '0\n';;
        *) cat "$work/race.err" >&2; fail "race read exit $rc";;
    esac
}
pu=$(race_result post "$p" 40 1 0)
cd=$(race_result comment "$c" 41 0 1)
counts post "$p" "$pu" 3
counts comment "$c" 3 "$cd"
user_counts "$a" "$pu" 11 11 "$cd"
others=
for voter in $keepers; do
    [ "$voter" = "$first" ] || others="$others $voter"
done
pv=$others
cv=$others
if [ "$pu" -eq 1 ]; then pv="$pv $first"; fi
if [ "$cd" -eq 1 ]; then cv="$cv $first"; fi
expect_list "$pv" run post_vote_list by_post "$p" 0 64
expect_list "$cv" run comment_vote_list by_comment "$c" 0 64
if [ "$pu" -eq 1 ]; then
    expect_list "$p $q" run post_vote_list by_user "$first" 0 64
else
    expect "$q" run post_vote_list by_user "$first" 0 64
fi
if [ "$cd" -eq 1 ]; then
    expect_list "$c $d" run comment_vote_list by_user "$first" 0 64
else
    expect "$d" run comment_vote_list by_user "$first" 0 64
fi
expect 37 run user_get "$a" flags
expect 12 run user_get "$a" modpoints
expect 987654 run user_get "$a" modpoints_expire
expect 2 run user_get "$a" posts
expect 2 run user_get "$a" comments

# Clean up using expected relations, not a possibly incomplete index.
for voter in $pv; do expect '' run post_vote_delete "$p" "$voter"; done
for voter in $cv; do expect '' run comment_vote_delete "$c" "$voter"; done
for voter in $voters; do
    expect '' run post_vote_delete "$q" "$voter"
    expect '' run comment_vote_delete "$d" "$voter"
    expect '' run post_vote_list by_user "$voter" 0 64
    expect '' run comment_vote_list by_user "$voter" 0 64
done
for id in "$p" "$q"; do
    counts post "$id" 0 0
    expect '' run post_vote_list by_post "$id" 0 64
done
for id in "$c" "$d"; do
    counts comment "$id" 0 0
    expect '' run comment_vote_list by_comment "$id" 0 64
    expect '' run comment_delete "$id"
done
user_counts "$a" 0 0 0 0
for id in "$p" "$q"; do expect '' run post_delete "$id"; done
expect 0 run user_get "$a" posts
expect 0 run user_get "$a" comments
expect '' run sub_delete "$s"
for voter in $voters; do expect '' run user_delete "$voter"; done
expect '' run user_delete "$a"
echo 'vote_parallel: checks passed'
