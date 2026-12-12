#!/bin/sh
# the nili built compiler must dump and check every .nili file exactly like the c one, exit code included
c=${1:-build/nili}
nili=${2:-build/nili-stage1}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
failed=0

for source in $(find tests examples src runtime -name '*.nili' | sort); do
    for mode in -t -p -c; do
        "$c" $mode "$source" > "$tmp/want" 2>&1
        echo "exit $?" >> "$tmp/want"
        "$nili" $mode "$source" > "$tmp/got" 2>&1
        echo "exit $?" >> "$tmp/got"
        if ! cmp -s "$tmp/want" "$tmp/got"; then
            echo "FAIL $mode $source:"
            diff "$tmp/want" "$tmp/got" | head -10
            failed=1
        fi
    done
done

[ $failed -eq 0 ] && echo "stage1 tests passed"
exit $failed
