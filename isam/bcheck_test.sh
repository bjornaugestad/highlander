#!/bin/sh
set -eu

if [ "$#" -lt 2 ]; then
    echo "Usage: $0 isam_test bcheck [runner ...]" >&2
    exit 2
fi

isam_test=$1
bcheck=$2
shift 2
directory=$(mktemp -d ./isam-bcheck-XXXXXX)
trap 'rm -rf -- "$directory"' 0
trap 'exit 1' HUP INT TERM

expect_status()
{
    expected=$1
    shift
    actual=0
    "$@" >"$directory/stdout" 2>"$directory/stderr" || actual=$?
    if [ "$actual" -ne "$expected" ]; then
        echo "Expected exit $expected, got $actual: $*" >&2
        cat "$directory/stdout" "$directory/stderr" >&2
        exit 1
    fi
}

"$@" "$isam_test" --persist-write "$directory"
base="$directory/data file"
dat="$base.dat"
idx="$base.idx"
mv "$directory/data.dat" "$dat"
mv "$directory/data.idx" "$idx"

check_pair()
{
    cp "$dat" "$directory/expected.dat"
    cp "$idx" "$directory/expected.idx"
    chmod 400 "$dat" "$idx"
    expected=$1
    shift
    expect_status "$expected" "$@" "$bcheck" "$base"
    cmp "$dat" "$directory/expected.dat"
    cmp "$idx" "$directory/expected.idx"
    chmod 600 "$dat" "$idx"
}

# A competing writer excludes bcheck even before opening this pair.
expect_status 1 flock -x "$directory" "$@" "$bcheck" "$base"
expect_status 0 flock -s "$directory" "$@" "$bcheck" "$base"
expect_status 1 flock -x "$idx" "$@" "$bcheck" "$base"

# Reject the old dictionary and nonzero reserved bytes.
printf '\001' | dd of="$idx" bs=1 seek=8 conv=notrunc 2>/dev/null
check_pair 1 "$@"
printf '\002' | dd of="$idx" bs=1 seek=8 conv=notrunc 2>/dev/null
printf '\001' | dd of="$idx" bs=1 seek=552 conv=notrunc 2>/dev/null
check_pair 1 "$@"
printf '\000' | dd of="$idx" bs=1 seek=552 conv=notrunc 2>/dev/null

# A torn application counter must fail without modifying either file.
printf '\001' | dd of="$dat" bs=1 seek=48 conv=notrunc 2>/dev/null
check_pair 1 "$@"
printf '\000' | dd of="$dat" bs=1 seek=48 conv=notrunc 2>/dev/null
check_pair 0 "$@"

# Empty definition slots and the reserved tail must remain zero.
for offset in 128 26751 26752 32767; do
    printf '\001' | dd of="$dat" bs=1 seek="$offset" conv=notrunc 2>/dev/null
    check_pair 1 "$@"
    grep -F -- "$dat: metadata or geometry" "$directory/stderr" >/dev/null
    printf '\000' | dd of="$dat" bs=1 seek="$offset" conv=notrunc 2>/dev/null
    check_pair 0 "$@"
done

# Page 1 lists deleted ID 2. Its payload may contain arbitrary bytes.
printf '\245' | dd of="$dat" bs=1 seek=32802 conv=notrunc 2>/dev/null
check_pair 0 "$@"
grep -Fx -- "$base: OK" "$directory/stdout" >/dev/null
test ! -s "$directory/stderr"

printf '\002' | dd of="$dat" bs=1 seek=32801 conv=notrunc 2>/dev/null
check_pair 1 "$@"
test ! -s "$directory/stdout"
grep -F -- "$dat: invalid slot state record=2" "$directory/stderr" >/dev/null
printf '\000' | dd of="$dat" bs=1 seek=32801 conv=notrunc 2>/dev/null

printf '\001' | dd of="$idx" bs=1 seek=4112 conv=notrunc 2>/dev/null
check_pair 1 "$@"
grep -F 'live record on free list record=1' "$directory/stderr" >/dev/null
printf '\002' | dd of="$idx" bs=1 seek=4112 conv=notrunc 2>/dev/null
printf '\001' | dd of="$idx" bs=1 seek=4104 conv=notrunc 2>/dev/null
check_pair 1 "$@"
grep -F -- "$idx: invalid record-list page or link page=1" "$directory/stderr" >/dev/null

# Remove the list and its page. Only the data scan reveals the error.
dd if="$idx" of="$directory/header" bs=4096 count=1 2>/dev/null
mv "$directory/header" "$idx"
printf '\000' | dd of="$idx" bs=1 seek=24 conv=notrunc 2>/dev/null
check_pair 1 "$@"
grep -F 'deleted record missing from free list record=2' "$directory/stderr" >/dev/null

rm "$idx"
expect_status 1 "$@" "$bcheck" "$base"
grep -F -- "$idx: open" "$directory/stderr" >/dev/null
test ! -e "$idx"
missing="$directory/missing"
expect_status 1 "$@" "$bcheck" "$missing"
test ! -s "$directory/stdout"
grep -F -- "$missing.dat:" "$directory/stderr" >/dev/null
test ! -e "$missing.dat"
test ! -e "$missing.idx"

expect_status 2 "$@" "$bcheck"
test ! -s "$directory/stdout"
grep -F 'Usage:' "$directory/stderr" >/dev/null
expect_status 2 "$@" "$bcheck" ""
grep -F 'Usage:' "$directory/stderr" >/dev/null
expect_status 2 "$@" "$bcheck" "$base" "$missing"
grep -F 'Usage:' "$directory/stderr" >/dev/null

echo "ISAM bcheck paired read-only command-line interface: OK"
