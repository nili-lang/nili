#!/bin/sh
set -eu
[ "$(uname -s)" = Linux ] || exit 0
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

mkdir "$tmp/captures"
${CC:-cc} -std=c11 tests/backend/process_argv.c -o "$tmp/path with space"
ln -s "$tmp/path with space" "$tmp/nili-process-argv-child"
printf '%s\n' 'printf "should not run a shell\n"' > "$tmp/no-shebang"
chmod +x "$tmp/no-shebang"
"$nili" build tests/backend/process_argv.nili -o "$tmp/parent"
export TMPDIR="$tmp/captures"
OS=Windows_NT PATH="$tmp:$PATH" timeout 10 \
    "$tmp/parent" "$tmp/path with space" "$tmp/missing" "$tmp/no-shebang"

status=0
NILI_RECORD="$tmp/tape" timeout 10 "$tmp/parent" record "$tmp/path with space" > "$tmp/first" 2> "$tmp/diagnostic" || status=$?
test "$status" -eq 101
printf '7\nrecorded input\nchild stderr\n' > "$tmp/want"
diff -u "$tmp/want" "$tmp/first"
rm "$tmp/path with space"
status=0
NILI_REPLAY="$tmp/tape" timeout 10 "$tmp/parent" > "$tmp/second" 2> "$tmp/diagnostic" || status=$?
test "$status" -eq 101
grep -Fq 'save process replay' "$tmp/diagnostic"
diff -u "$tmp/want" "$tmp/second"

test -z "$(find "$tmp/captures" -mindepth 1 -print -quit)"
printf 'native process argv tests passed\n'
