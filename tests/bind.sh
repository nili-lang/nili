#!/bin/sh
# makes a module from tests/bind/odd.h, which has everything that is odd in c headers, and calls the c code behind it.
# usage: tests/bind.sh build/nili
nili=$(cd "$(dirname "${1:-build/nili}")" && pwd)/$(basename "${1:-build/nili}")
if ! command -v clang > /dev/null; then
    echo "bind tests need clang, skipped"
    exit 0
fi
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
cp tests/bind/* "$tmp"
cd "$tmp" || exit 1
export NO_COLOR=1
failed=0

fail() {
    echo "FAIL $1"
    failed=1
}

# what a command says, and that it fails
refuses() {
    want=$1
    shift
    "$nili" "$@" > said 2>&1 && fail "$*: should not work"
    grep -q -- "$want" said || { fail "$*: no '$want' in"; cat said; }
}

"$nili" bind odd.h > said 2>&1 || { fail "bind odd.h"; cat said; }
for level in -O0 -O3; do
    "$nili" build main.nili -o main.exe $level odd.c odd_inline.c > said 2>&1 || { fail "build $level"; cat said; }
    ./main.exe 2>&1 | tr -d '\r' > got
    diff want.txt got || fail "main $level"
done
# a long double is a plain double on some systems, macos on arm is one. there these two can be called
wide="no_way no_way_too"
if [ "$(echo __SIZEOF_LONG_DOUBLE__ | clang -E -P -x c -)" = 8 ]; then
    for name in $wide; do
        grep -q "func $name(" odd.nili || fail "$name is missing"
    done
    wide=
fi
for name in SQUARE HERE ODD_OPEN $wide; do
    grep -q "^// .*\b$name\b" odd.nili || fail "$name is not in the list of what is missing"
done

# again over its own file, with another name, and never over somebody else's
"$nili" bind odd.h > said 2>&1 || { fail "bind twice"; cat said; }
"$nili" bind -DODD_MORE odd.h part.h -o again.nili > said 2>&1 || { fail "bind -o"; cat said; }
refuses "is there already" bind odd.h -o main.nili
refuses "clang can't read this" bind no_such_header.h
refuses "which header" bind
refuses "has no --what" bind --what odd.h

# in a project, with the c files in nili.toml
mkdir project && cp odd.h part.h odd.c odd.nili odd_inline.c main.nili project
printf 'name = "odd"\nlink = ["odd.c", "odd_inline.c", "-I.", "-DODD_MORE"]\n' > project/nili.toml
(cd project && "$nili" run 2>&1 | tr -d '\r') > got
diff want.txt got || fail "project"

[ $failed -eq 0 ] && echo "bind tests passed"
exit $failed
