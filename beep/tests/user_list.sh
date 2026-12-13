#!/bin/sh
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
add() { "$BEEP_CLI_DIR/beep_user_add" -p "$port" "$@"; }
delete() { "$BEEP_CLI_DIR/beep_user_delete" -p "$port" "$@"; }
list() { "$BEEP_CLI_DIR/beep_user_list" -p "$port" "$@"; }
fail() { echo "user_list: $*" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

parent=$(add list_parent 'List Parent' list_parent@example.invalid 100)
other=$(add list_other 'List Other' list_other@example.invalid 100)
for i in 1 2 3 4 5; do
    add "list_$i" "List $i" "list_$i@example.invalid" 101 "$parent"
done >"$work/children"
child=$(add list_unrelated 'List Unrelated' list_unrelated@example.invalid \
    102 "$other")

# Scan without relying on numerical ordering of native B-tree keys.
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

scan recommended_by "$parent" >"$work/scan"
sort "$work/children" >"$work/expected"
sort "$work/scan" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong recommendations'
[ "$(list recommended_by "$other" 0 64)" = "$child" ] ||
    fail 'wrong recommender'
[ -z "$(list recommended_by "$child" 0 64)" ] || fail 'nonempty leaf'
[ -z "$(list recommended_by 9223372036854775807 0 64)" ] ||
    fail 'nonempty unknown recommender'
list recommended_by "$parent" 0 64 >"$work/one-page"
cmp "$work/one-page" "$work/scan" || fail 'inconsistent page ordering'

# The continuation key may be deleted between requests.
first=$(head -n 1 "$work/scan")
scan >"$work/before-delete"
delete "$first"
list recommended_by "$parent" "$first" 64 >"$work/remainder"
tail -n +2 "$work/scan" >"$work/expected"
cmp "$work/expected" "$work/remainder" || fail 'deleted cursor key'

# The primary scan includes both parents and all surviving children.
scan >"$work/all"
sort "$work/all" | uniq -d >"$work/duplicates"
[ ! -s "$work/duplicates" ] || fail 'duplicate primary record'
for id in "$parent" "$other" "$child" $(cat "$work/remainder"); do
    grep -Fxq "$id" "$work/all" || fail "missing user $id"
done
if grep -Fxq "$first" "$work/all"; then fail 'deleted record found'; fi
# Check that primary scan can resume across a deleted key too.
list "$first" 64 >"$work/after-primary"
awk -v id="$first" 'seen { print } $0 == id { seen=1 }' \
    "$work/before-delete" | head -n 64 >"$work/primary-expected"
cmp "$work/primary-expected" "$work/after-primary" ||
    fail 'deleted primary cursor key'
[ "$(list recommended_by "$parent" 0 1)" = \
    "$(head -n 1 "$work/remainder")" ] || fail 'limit one'

for id in $(cat "$work/remainder"); do delete "$id"; done
[ -z "$(list recommended_by "$parent" 0 64)" ] || fail 'stale index'
delete "$child"
delete "$other"
delete "$parent"
echo 'user_list: checks passed'
