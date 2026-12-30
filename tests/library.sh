#!/bin/sh
# nili build --lib: a library that c, c++ and python use
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fail() {
    echo "FAIL library: $*"
    exit 1
}
case $(uname -s) in
    Darwin) suffix=dylib ;;
    *_NT*) suffix=dll ;;
    *) suffix=so ;;
esac

"$nili" build tests/library/seal.nili -o "$tmp/libseal.$suffix" --lib || fail "it does not build"
sed 's/libseal\.[a-z]*/libseal/' "$tmp/libseal.h" | tr -d '\r' | diff tests/library/seal.h - || fail "the header"
cp "$tmp/libseal.h" "$tmp/seal.h"

if command -v cc > /dev/null 2>&1; then
    case $suffix in
        dll) set -- "$tmp/libseal.dll" ;;
        *) set -- "-L$tmp" -lseal "-Wl,-rpath,$tmp" ;;
    esac
    cc -Wall -Wextra -Werror "-I$tmp" tests/library/use.c -o "$tmp/use" "$@" || fail "c can't use it"
    "$tmp/use" | tr -d '\r' | diff tests/library/use.out - || fail "c got something else"
    cc -x c++ -Wall -Werror "-I$tmp" -fsyntax-only tests/library/use.c || fail "c++ can't read the header"
fi
python=
for p in python3 python; do
    [ -n "$python" ] || ! "$p" -c '' > /dev/null 2>&1 || python=$p
done
if [ -n "$python" ]; then
    "$python" tests/library/use.py "$tmp/libseal.$suffix" > /dev/null || fail "python can't use it"
    code=0
    "$python" tests/library/use.py "$tmp/libseal.$suffix" panic > /dev/null 2> "$tmp/said" || code=$?
    [ $code = 101 ] && grep -q "seal.nili.*division by zero" "$tmp/said" || fail "a panic gave $code: $(cat "$tmp/said")"
fi

wrong() {
    want=$1
    shift
    "$nili" build "$@" > "$tmp/said" 2>&1 && fail "$* was taken"
    grep -q "$want" "$tmp/said" || fail "$* said: $(cat "$tmp/said")"
}
echo 'func main() { print("hi"); }' > "$tmp/none.nili"
wrong "needs an extern func with a body" "$tmp/none.nili" -o "$tmp/none" --lib
wrong "can't be -static" tests/library/seal.nili -o "$tmp/none" --lib -static

# in a project it goes into build, named so that -lname finds it
mkdir -p "$tmp/p"
printf 'name = "seal"\nmain = "seal.nili"\n' > "$tmp/p/nili.toml"
cp tests/library/seal.nili tests/library/more.nili "$tmp/p"
case $nili in /*) ;; *) nili=$PWD/$nili ;; esac
(cd "$tmp/p" && "$nili" build --lib > /dev/null) || fail "a project"
case $suffix in dll) made=seal ;; *) made=libseal ;; esac
[ -f "$tmp/p/build/$made.$suffix" ] && [ -f "$tmp/p/build/$made.h" ] || fail "a project makes $(ls "$tmp/p/build")"
echo "library tests passed"
