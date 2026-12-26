#!/bin/sh
set -eu

hello=$1
bcheck=$2
test_program=$3
shift 3
dir=$(mktemp -d ./isam-hello-XXXXXX)
trap 'rm -rf -- "$dir"' EXIT

check_run()
{
    id=$1
    slot=$2
    shift 2
    printf "id=%s slot=%s %s\n" "$id" "$slot" "Hello, world!" \
        "$id" "$slot" "Hello, boa!" >"$dir/expected"
    "$@" "$hello" "$dir/" >"$dir/output"
    diff -u "$dir/expected" "$dir/output"
    "$@" "$bcheck" "$dir/hello"
}

check_run 1 1 "$@"
# The fixture keeps application ID 17 in the first physical slot.
"$@" "$test_program" --hello-seed "$dir"
for id in 33 49; do
    check_run "$id" 2 "$@"
    "$@" "$test_program" --hello-check "$dir"
done

reject()
{
    rc=0
    "$@" "$hello" "$dir" >"$dir/output" 2>"$dir/error" || rc=$?
    if [ "$rc" -ne 1 ] || [ ! -s "$dir/error" ] || [ -s "$dir/output" ]; then
        cat "$dir/error" >&2
        echo "Expected hello to reject the file, got status $rc" >&2
        exit 1
    fi
}

# Never replace the surviving half of an incomplete pair.
cp "$dir/hello.dat" "$dir/data"
mv "$dir/hello.idx" "$dir/index"
reject "$@"
cmp "$dir/data" "$dir/hello.dat"
test ! -e "$dir/hello.idx"
mv "$dir/index" "$dir/hello.idx"
cp "$dir/hello.idx" "$dir/index"
rm "$dir/hello.dat"
reject "$@"
cmp "$dir/index" "$dir/hello.idx"
test ! -e "$dir/hello.dat"

# A valid pair with a different record size is not a greeting file.
"$@" "$test_program" --persist-write "$dir"
mv "$dir/data.dat" "$dir/hello.dat"
mv "$dir/data.idx" "$dir/hello.idx"
cp "$dir/hello.dat" "$dir/data"
cp "$dir/hello.idx" "$dir/index"
reject "$@"
cmp "$dir/data" "$dir/hello.dat"
cmp "$dir/index" "$dir/hello.idx"
