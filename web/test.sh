#!/bin/sh
# builds tests/run and examples for the browser, runs them in node and compares with the same .out files as run.sh.
# sh web/test.sh [compiler], build/web/nili-native when it is not given
# these need asm, processes, sockets, threads that wait, c functions, or a deeper stack than javascript has
skip="asm asm_outputs module_asm os_run http_server https websocket hostile net async extern c_calls stack_overflow stack_overflow_async stack_overflow_thread deep_value deep_values deep_boxed_func deep_thread os_start udp thread_panic std_signal"
nili=${1:-build/web/nili-native}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
export nili tmp

one() {
    source=$1
    base=${source%.nili}
    name=$(basename "$base")
    exe="$tmp/$(echo "$base" | tr / _)"
    if ! env -u HOME -u XDG_CACHE_HOME "$nili" build "$source" -o "$exe" -O1 2> "$exe.err"; then
        echo "FAIL $name: build failed: $(grep -m1 error "$exe.err")"
        return
    fi
    [ -f "$base.out" ] || return 0
    input=/dev/null
    [ -f "$base.in" ] && input="$base.in"
    set --
    [ -f "$base.args" ] && eval "set -- $(cat "$base.args")"
    timeout 60 node --stack-size=7000 web/node.mjs "$exe" "$@" < "$input" > "$exe.actual" 2> "$exe.stderr"
    echo "exit $?" >> "$exe.actual"
    if [ -s "$exe.stderr" ]; then
        echo "stderr:" >> "$exe.actual"
        cat "$exe.stderr" >> "$exe.actual"
    fi
    cmp -s "$exe.actual" "$base.out" && echo "ok $name" || { echo "FAIL $name:"; diff "$base.out" "$exe.actual" | head -${lines:-8}; }
}

if [ "$2" ]; then
    one "$2"
    exit
fi
ls tests/run/*.nili examples/*.nili | grep -vE "/($(echo $skip | tr ' ' '|'))\.nili" | xargs -P "$(nproc)" -n 1 sh "$0" "$nili" > "$tmp/all"
grep -v '^ok' "$tmp/all"
echo "$(grep -c '^ok' "$tmp/all") ok, $(grep -c '^FAIL' "$tmp/all") failed"
[ "$(grep -c '^FAIL' "$tmp/all")" = 0 ]
