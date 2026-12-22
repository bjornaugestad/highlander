#!/bin/sh
set -eu

if [ "$#" -ne 2 ]; then
    echo "Usage: $0 isam_test bcheck" >&2
    exit 2
fi

isam_test=$1
bcheck=$2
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

"$isam_test" --persist-write "$directory"
file="$directory/data file.dat"
mv "$directory/data.dat" "$file"
cp "$file" "$directory/expected"
chmod 400 "$file"

expect_status 0 "$bcheck" "$file"
grep -Fx -- "$file: OK" "$directory/stdout" >/dev/null
test ! -s "$directory/stderr"
cmp "$file" "$directory/expected"

# A deleted slot with a zero payload is valid.
chmod 600 "$file"
dd if=/dev/zero of="$file" bs=1 seek=161 count=33 conv=notrunc 2>/dev/null
cp "$file" "$directory/expected"
expect_status 0 "$bcheck" "$file"
grep -Fx -- "$file: OK" "$directory/stdout" >/dev/null
test ! -s "$directory/stderr"
cmp "$file" "$directory/expected"

# Corrupt the state of the second 32-byte record's slot.
printf '\002' | dd of="$file" bs=1 seek=161 count=1 conv=notrunc 2>/dev/null
cp "$file" "$directory/expected"
expect_status 1 "$bcheck" "$file"
test ! -s "$directory/stdout"
grep -F -- "$file:" "$directory/stderr" >/dev/null
cmp "$file" "$directory/expected"

missing="$directory/missing.dat"
expect_status 1 "$bcheck" "$missing"
test ! -s "$directory/stdout"
grep -F -- "$missing:" "$directory/stderr" >/dev/null
test ! -e "$missing"

expect_status 2 "$bcheck"
test ! -s "$directory/stdout"
grep -F 'Usage:' "$directory/stderr" >/dev/null
expect_status 2 "$bcheck" ""
grep -F 'Usage:' "$directory/stderr" >/dev/null
expect_status 2 "$bcheck" "$file" "$missing"
grep -F 'Usage:' "$directory/stderr" >/dev/null

echo "ISAM bcheck command-line interface: OK"
