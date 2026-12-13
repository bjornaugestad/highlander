#!/bin/sh
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
run() { cmd=$1; shift; "$BEEP_CLI_DIR/beep_$cmd" -p "$port" "$@"; }
list() { run sub_list "$@"; }
fail() { echo "sub_list: $*" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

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
        page=$(list "$@" "$after" 2) || fail 'list request failed'
        [ -n "$page" ] || break
        printf '%s\n' "$page"
        n=$(printf '%s\n' "$page" | wc -l)
        [ "$n" -le 2 ] || fail 'page exceeds limit'
        next=$(printf '%s\n' "$page" | tail -n 1)
        [ "$next" != "$after" ] || fail 'cursor did not advance'
        after=$next
        pages=$((pages + 1))
        [ "$pages" -lt 100 ] || fail 'scan did not terminate'
    done
}

# Preserve any records created by earlier tests.
scan >"$work/baseline"
a=$(run user_add sublist_a 'Sublist A' sublist_a@example.invalid 100)
b=$(run user_add sublist_b 'Sublist B' sublist_b@example.invalid 100)
c=$(run user_add sublist_c 'Sublist C' sublist_c@example.invalid 100)
for i in 1 2 3 4 5; do
    run sub_add "$a" 101 "sublist_$i" "Title $i" "Description $i"
done >"$work/children"
other=$(run sub_add "$b" 102 sublist_other Other '')

scan by_creator "$a" >"$work/scan"
sort "$work/children" >"$work/expected"
sort "$work/scan" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong creator records'
[ "$(list by_creator "$b" 0 64)" = "$other" ] ||
    fail 'wrong second creator'
empty=$(list by_creator "$c" 0 64)
[ -z "$empty" ] || fail 'nonempty creator'
empty=$(list by_creator 9223372036854775807 0 64)
[ -z "$empty" ] ||
    fail 'nonempty unknown creator'
list by_creator "$a" 0 64 >"$work/one-page"
cmp "$work/one-page" "$work/scan" || fail 'inconsistent page ordering'
expect_status 2 list 0 0
expect_status 2 list 0 65
expect_status 2 list -1 1
expect_status 2 list by_creator 0 0 1

# Compare the primary scan against the exact set, not numeric ordering.
scan >"$work/before-delete"
{ cat "$work/baseline" "$work/children"; printf '%s\n' "$other"; } |
    sort >"$work/expected"
sort "$work/before-delete" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong primary records'

# Rename without altering the creator index or primary order.
first=$(head -n 1 "$work/scan")
run sub_update "$first" name sublist_renamed
[ "$(run sub_get name sublist_renamed id)" = "$first" ] ||
    fail 'wrong renamed record'
[ "$(list by_creator "$a" 0 1)" = "$first" ] || fail 'limit one'

# A deleted continuation key must still be usable in both indexes.
run sub_delete "$first"
list by_creator "$a" "$first" 64 >"$work/remainder"
tail -n +2 "$work/scan" >"$work/expected"
cmp "$work/expected" "$work/remainder" || fail 'deleted creator cursor'
list "$first" 64 >"$work/after-primary"
awk -v id="$first" 'seen { print } $0 == id { seen=1 }' \
    "$work/before-delete" | head -n 64 >"$work/primary-expected"
cmp "$work/primary-expected" "$work/after-primary" ||
    fail 'deleted primary cursor'

for id in $(cat "$work/remainder"); do run sub_delete "$id"; done
run sub_delete "$other"
empty=$(list by_creator "$a" 0 64)
[ -z "$empty" ] || fail 'stale creator index'
empty=$(list by_creator "$b" 0 64)
[ -z "$empty" ] || fail 'stale creator index'
run user_delete "$a"
run user_delete "$b"
run user_delete "$c"
scan >"$work/after-cleanup"
cmp "$work/baseline" "$work/after-cleanup" || fail 'cleanup mismatch'
echo 'sub_list: checks passed'
