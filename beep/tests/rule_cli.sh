#!/bin/sh
set -eu
[ "$#" -eq 2 ] && [ "$1" = -p ] || exit 2
port=$2
: "${BEEP_CLI_DIR:?}"
run() { cmd=$1; shift; "$BEEP_CLI_DIR/beep_$cmd" -p "$port" "$@"; }
add() { run rule_add "$@"; }
get() { run rule_get "$@"; }
update() { run rule_update "$@"; }
delete() { run rule_delete "$@"; }
list() { run rule_list "$@"; }
fail() { echo "rule_cli: $*" >&2; exit 1; }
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
    sub=$1
    after=0
    pages=0
    while :; do
        page=$(list "$sub" "$after" 1) || fail 'list failed'
        [ -n "$page" ] || break
        [ "$(printf '%s\n' "$page" | wc -l)" -eq 1 ] || fail 'limit'
        [ "$page" != "$after" ] || fail 'cursor did not advance'
        printf '%s\n' "$page"
        after=$page
        pages=$((pages + 1))
        [ "$pages" -lt 100 ] || fail 'scan did not terminate'
    done
}
owner=$(run user_add rule_owner 'Rule Owner' rule_owner@example.invalid 100)
s=$(run sub_add "$owner" 200 rule_sub 'Rules' '')
t=$(run sub_add "$owner" 201 rule_other 'Other' '')
expect '' list "$s" 0 64
a=$(add "$s" 20 'Be civil')
b=$(add "$s" 10 'Stay on topic')
c=$(add "$s" 10 '')
d=$(add "$t" 0 'Other rule')
[ "$a" -gt 0 ] && [ "$b" -gt "$a" ] && [ "$c" -gt "$b" ] || fail 'IDs'
expect "$a" get "$a" id
expect "$s" get "$a" sub_id
expect 20 get "$a" position
expect 'Be civil' get "$a" text
expect '' get "$c" text
expect '' update "$a" text 'Be kind'
expect 20 get "$a" position
expect '' update "$a" position 4294967295
expect 4294967295 get "$a" position
expect 'Be kind' get "$a" text
expect "$s" get "$a" sub_id
expect '' update "$a" text ''
expect '' get "$a" text
max=$(printf '%01023d' 0)
expect '' update "$a" text "$max"
expect "$max" get "$a" text
expect_status 2 update "$a" text "${max}x"
expect "$max" get "$a" text
expect_status 2 update "$a" position 4294967296
expect_status 2 get "$a" bogus
expect_status 2 add "$s" -1 x
expect_status 4 add 9223372036854775807 1 x
expect_status 4 get 9223372036854775807 id
expect_status 4 update 9223372036854775807 text x
expect_status 4 delete 9223372036854775807
expect_status 2 list "$s" 0 0
expect_status 2 list "$s" 0 65
expect_status 2 list "$s" -1 1
expect '' list 9223372036854775807 0 64
scan "$s" >"$work/scan"
printf '%s\n' "$a" "$b" "$c" | sort >"$work/expected"
sort "$work/scan" >"$work/actual"
cmp "$work/expected" "$work/actual" || fail 'wrong rule set'
list "$s" 0 64 >"$work/page"
cmp "$work/scan" "$work/page" || fail 'page ordering'
expect "$d" list "$t" 0 64
first=$(head -n 1 "$work/scan")
expect '' delete "$first"
expect_status 4 get "$first" id
expect_status 4 delete "$first"
list "$s" "$first" 64 >"$work/page"
tail -n +2 "$work/scan" >"$work/expected"
cmp "$work/expected" "$work/page" || fail 'deleted cursor'
# Deleting a Sub cascades only its own rules.
expect '' run sub_delete "$s"
expect '' list "$s" 0 64
for id in $(cat "$work/scan"); do expect_status 4 get "$id" id; done
expect "$d" list "$t" 0 64
expect 'Other rule' get "$d" text
expect '' run sub_delete "$t"
expect_status 4 get "$d" id
expect '' run user_delete "$owner"
echo 'rule_cli: checks passed'
