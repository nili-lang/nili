#!/bin/sh
# nili build --target: every system builds a program for all of them and runs its own. with a directory after nili the
# programs stay there, for the other machines of the ci
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
out=${2:-$tmp}
mkdir -p "$out"
fail() {
    echo "FAIL cross: $*"
    exit 1
}

for target in linux linux-arm macos windows; do
    "$nili" build tests/cross/main.nili -o "$out/main-$target" --target $target || fail "$target does not build"
    "$nili" build tests/library/seal.nili -o "$out/seal-$target" --lib --target $target || fail "a library for $target"
done
# elf for x86-64 and arm64, mach-o for arm64, and an exe
begins() {
    got=$(od -An -tx1 -N20 "$1" | tr -d ' \n')
    case $got in $2) ;; *) fail "$1 begins with $got" ;; esac
}
begins "$out/main-linux" '7f454c460201*3e00'
begins "$out/main-linux-arm" '7f454c460201*b700'
begins "$out/main-macos" 'cffaedfe0c000001*'
begins "$out/main-windows.exe" '4d5a*'

case $(uname -s)-$(uname -m) in
    Linux-x86_64) mine=main-linux lib=seal-linux.so ;;
    Linux-aarch64) mine=main-linux-arm lib=seal-linux-arm.so ;;
    Darwin-arm64) mine=main-macos lib=seal-macos.dylib ;;
    *_NT*) mine=main-windows.exe lib=seal-windows.dll ;;
    *) mine= ;;
esac
[ -z "$mine" ] || sh tests/cross/run.sh "$out/$mine" "$out/$lib" || fail "$mine"

# a project puts them next to its own
mkdir -p "$tmp/p"
printf 'name = "demo"\nmain = "main.nili"\n' > "$tmp/p/nili.toml"
echo 'func main() { print("demo"); }' > "$tmp/p/main.nili"
case $nili in /*) ;; *) nili=$PWD/$nili ;; esac
(cd "$tmp/p" && "$nili" build --target windows > /dev/null && [ -f build/demo-windows.exe ]) || fail "a project"

wrong() {
    want=$1
    shift
    "$nili" build "$tmp/p/main.nili" -o "$tmp/no" "$@" > "$tmp/said" 2>&1 && fail "$* was taken"
    grep -q "$want" "$tmp/said" || fail "$* said: $(cat "$tmp/said")"
}
wrong "no target 'amiga'" --target amiga
wrong "no target ''" --target
wrong "march=native" --target windows --march=native
echo 'int one(void) { return 1; }' > "$tmp/one.c"
wrong "compiled for another system" --target windows "$tmp/one.c"
echo 'extern func no_such_function(); func main() { ikwid { no_such_function(); } }' > "$tmp/p/main.nili"
for target in linux macos windows; do
    wrong "no_such_function" --target $target
done
echo "cross tests passed"
