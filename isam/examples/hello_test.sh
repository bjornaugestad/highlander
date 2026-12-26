#!/bin/sh
set -eu

hello=$1
bcheck=$2
shift 2
dir=$(mktemp -d ./isam-hello-XXXXXX)
trap 'rm -rf -- "$dir"' EXIT

printf '%s\n' 'Hello, world!' 'Hello, boa!' >"$dir/expected"
"$@" "$hello" "$dir" >"$dir/output"
diff -u "$dir/expected" "$dir/output"
"$@" "$bcheck" "$dir/hello"

# A second run must leave the existing pair alone.
cp "$dir/hello.dat" "$dir/data"
cp "$dir/hello.idx" "$dir/index"
rc=0
"$@" "$hello" "$dir" >"$dir/output" 2>"$dir/error" || rc=$?
if [ "$rc" -ne 1 ] || ! grep -q '^isam_file_create:' "$dir/error"; then
    cat "$dir/error" >&2
    echo "Expected exclusive creation to fail, got status $rc" >&2
    exit 1
fi

cmp "$dir/data" "$dir/hello.dat"
cmp "$dir/index" "$dir/hello.idx"
