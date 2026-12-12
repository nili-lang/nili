#!/bin/sh
# builds every tests/run/*.nili, runs it and compares stdout, the exit code and any stderr with the .out file.
# an optional .in file is its stdin, an optional .args file its arguments where $tmp is a scratch directory.
# examples/*.nili are the same, except one without a .out only has to build

nili=${1:-build/nili}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
failed=0

for source in tests/run/*.nili examples/*.nili; do
    base=${source%.nili}
    name=$(basename "$base")
    exe="$tmp/$(echo "$base" | tr / _)"
    # its asm is x86_64
    if [ "$name" = asm ] && [ "$(uname -m)" != x86_64 ]; then
        continue
    fi

    if ! "$nili" build "$source" -o "$exe"; then
        echo "FAIL $name: build failed"
        failed=1
        continue
    fi
    [ -f "$base.out" ] || continue

    input=/dev/null
    [ -f "$base.in" ] && input="$base.in"
    set --
    [ -f "$base.args" ] && eval "set -- $(cat "$base.args")"

    "$exe" "$@" < "$input" > "$exe.actual" 2> "$exe.stderr"
    echo "exit $?" >> "$exe.actual"

    if [ -s "$exe.stderr" ]; then
        echo "stderr:" >> "$exe.actual"
        cat "$exe.stderr" >> "$exe.actual"
    fi

    if ! cmp -s "$exe.actual" "$base.out"; then
        echo "FAIL $name:"
        diff "$base.out" "$exe.actual"
        failed=1
    fi
done

[ "$failed" -eq 0 ] && echo "run tests passed"
exit "$failed"
