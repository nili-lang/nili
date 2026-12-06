#!/bin/sh
# builds every tests/run/*.nili, runs it and compares stdout, the exit code and any stderr with the .out file.
# an optional .in file is its stdin, an optional .args file its arguments where $tmp is a scratch directory

nili=${1:-build/nili}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
failed=0

for source in tests/run/*.nili; do
    name=$(basename "$source" .nili)

    if ! "$nili" build "$source" -o "$tmp/$name"; then
        echo "FAIL $name: build failed"
        failed=1
        continue
    fi

    input=/dev/null
    [ -f "tests/run/$name.in" ] && input="tests/run/$name.in"
    set --
    [ -f "tests/run/$name.args" ] && eval "set -- $(cat "tests/run/$name.args")"

    "$tmp/$name" "$@" < "$input" > "$tmp/$name.actual" 2> "$tmp/$name.stderr"
    echo "exit $?" >> "$tmp/$name.actual"

    if [ -s "$tmp/$name.stderr" ]; then
        echo "stderr:" >> "$tmp/$name.actual"
        cat "$tmp/$name.stderr" >> "$tmp/$name.actual"
    fi

    if ! cmp -s "$tmp/$name.actual" "tests/run/$name.out"; then
        echo "FAIL $name:"
        diff "tests/run/$name.out" "$tmp/$name.actual"
        failed=1
    fi
done

# examples only need to build, so they cant silently rot
for source in examples/*.nili; do
    name=$(basename "$source" .nili)

    if ! "$nili" build "$source" -o "$tmp/example_$name"; then
        echo "FAIL example $name: build failed"
        failed=1
    fi
done

[ "$failed" -eq 0 ] && echo "run tests passed"
exit "$failed"
