#!/bin/sh
# nili docs of a package: as text and as pages. --update takes what comes out as right
set -eu
nili=${1:-build/nili}
case $nili in /*) ;; *) nili=$PWD/$nili ;; esac
here=$PWD/tests/pages
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fail() {
    echo "FAIL pages: $*"
    exit 1
}
same() {
    tr -d '\r' < "$1" > "$tmp/plain"
    [ "${update:-}" = 1 ] && cp "$tmp/plain" "$here/$2"
    diff "$here/$2" "$tmp/plain" || fail "$2"
}
[ "${2:-}" = --update ] && update=1

cp -R tests/pages "$tmp/shapes"
cd "$tmp/shapes"
"$nili" check shapes.nili || fail "the package"
"$nili" docs . > "$tmp/text" || fail "docs ."
same "$tmp/text" text.want
"$nili" docs --html > "$tmp/said" || fail "docs --html"
grep -q "9 names in 2 modules, 3 without a comment" "$tmp/said" || fail "it said $(cat "$tmp/said")"
same build/docs/index.html index.want
same build/docs/shapes.html shapes.want
same build/docs/names.js names.want
[ -f build/docs/style.css ] && [ -f build/docs/find.js ] && [ -f build/docs/more.units.html ] || fail "a file is missing"
[ ! -f build/docs/tests.other.html ] || fail "the tests have a page"

# a project that uses it sees the same
mkdir "$tmp/user"
cd "$tmp/user"
printf 'name = "user"\n' > nili.toml
echo 'func main() {}' > main.nili
"$nili" add ../shapes > /dev/null || fail "add"
"$nili" docs shapes > "$tmp/text" || fail "docs shapes"
same "$tmp/text" text.want
"$nili" docs --html > "$tmp/said" 2>&1 && fail "a program with nothing pub has pages"
grep -q "nothing here is pub" "$tmp/said" || fail "it said $(cat "$tmp/said")"
"$nili" docs nothing > "$tmp/said" 2>&1 && fail "docs nothing"
grep -q "no std module named nothing" "$tmp/said" || fail "it said $(cat "$tmp/said")"
echo "pages tests passed"
