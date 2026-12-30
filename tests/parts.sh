#!/bin/sh
# big programs are compiled in parts, which the cache keeps one by one. whatever the cache has, however many cores there
# are and however many builds run at once, the same source has to give the same program.
# usage: tests/parts.sh build/nili
nili=$(cd "$(dirname "${1:-build/nili}")" && pwd)/$(basename "${1:-build/nili}")
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
failed=0
fail() {
    echo "FAIL parts: $1"
    failed=1
}

# n functions that call each other, own memory, use globals and a table of funcs, and one with an undo
program() {
    awk -v n="$1" 'BEGIN {
        print "mut total = 0;\nmut names: Vec[String] = Vec.new();\nLIMIT = 1000;"
        print "struct Item { name: String, value: int }"
        print "func twice(f: &func(int) -> int, x: int) -> int { return f(f(x)); }"
        for (i = 0; i < n; i++) {
            printf "func work%d(x: int) -> int {\n    mut items: Vec[Item] = Vec.new();\n", i
            printf "    for i in 0..3 { items.push(Item { name: f\"n{x + i}\", value: (x * %d + i) %% LIMIT }); }\n", i + 3
            print "    mut sum = 0;\n    for item in items { sum += item.value + len(item.name); }"
            printf "    total += sum %% 7;\n    if sum %% 11 == 0 { names.push(items[%d].name.clone()); }\n", i % 3
            if (i > 0) printf "    if x > 0 { sum += work%d(x - 1) %% 100; }\n", i - 1
            if (i > 40) printf "    if x %% 2 == 1 { sum += work%d(x / 2) %% 10; }\n", i - 40
            print "    return sum + twice(func(y: int) -> int { return y + x; }, sum % 5);\n}"
        }
        print "func main() {\n    mut all = 0;"
        for (i = 0; i < n; i++) printf "    all += work%d(%d);\n", i, i % 4
        print "    print(all, total, len(names), names[0]);\n}"
    }'
}

XDG_CACHE_HOME=$tmp/cache
LOCALAPPDATA=$tmp/cache
export XDG_CACHE_HOME LOCALAPPDATA
mkdir "$tmp/cache"
cd "$tmp" || exit 1

build() {
    out=$1
    shift
    "$nili" build big.nili -o "$out" "$@" || fail "$out does not build"
}

# the linker writes a time or a name into some programs, so only linux compares them byte by byte
same() {
    if [ "$(./"$1")" != "$want" ]; then
        fail "$1 prints something else"
    fi
    if [ "$(uname -s)" = Linux ] && ! cmp -s "$1" "$2"; then
        fail "$1 is not the same program as $2"
    fi
}

cached() {
    find "$tmp/cache" -name "nili-$1-*"
}

want=
for size in 30 400; do
    program $size > big.nili
    want=
    for level in -O0 -O3; do
        build first $level
        # every level prints the same
        [ -z "$want" ] && want=$(./first)
        [ -z "$want" ] && fail "a program of $size functions prints nothing"
        same first first
        [ "$(cached part | wc -l)" -gt 1 ] || fail "$size functions at $level were not made in parts"

        build again $level
        same again first

        # only the parts are left
        cached object | while read -r f; do rm "$f"; done
        build from_parts $level
        same from_parts first

        # half of a part, and one that is gone
        broken=$(cached part | sort | head -1)
        head -c 100 "$broken" > cut && cp cut "$broken"
        rm "$(cached part | sort | tail -1)"
        build repaired $level
        same repaired first
    done
    if command -v taskset > /dev/null 2>&1; then
        cached '*' | while read -r f; do rm "$f"; done
        taskset -c 0 "$nili" build big.nili -o one_core -O3 || fail "one core does not build"
        same one_core first
    fi
done

# a change in one function, with a new text and a new type in it, leaves most parts as they are, and so
# does a new line above everything. panics say the right line all the same
program 400 > big.nili
build before -O3
all=$(cached part | wc -l)
awk '!/^func work200\(/ { print } /^func work200\(/ { print $0 " if x == 77 { fresh: Vec[(int, String)] = Vec.new(); print(\"a new text\", len(fresh)); }" }' big.nili > edited.nili
mv edited.nili big.nili
build edited -O3
want=$(./before)
same edited edited
made=$(($(cached part | wc -l) - all))
[ $made -ge 1 ] && [ $made -le 6 ] || fail "$made new parts for one changed function"

# nor does a func value in the first of them, the others keep their names
all=$(cached part | wc -l)
awk '!/^func work0\(/ { print } /^func work0\(/ { print $0 " plus = func(y: int) -> int { return y + 1; }; if plus(x) == 77 { print(1); }" }' big.nili > edited.nili
mv edited.nili big.nili
build valued -O3
[ "$(./valued)" = "$want" ] || fail "valued prints something else"
made=$(($(cached part | wc -l) - all))
[ $made -ge 1 ] && [ $made -le 6 ] || fail "$made new parts for one new func value"

# lines are counted from the start of a function there
program 900 > big.nili
awk '!/^func main/ { print } /^func main/ { print "func bad(x: [int; 3], i: int) -> int {\n    return x[i];\n}\n" $0 "\n    if total == -1 { print(bad([1, 2, 3], 7)); }" }' big.nili > edited.nili
sed 's/total == -1/total != -1/' edited.nili > big.nili
line=$(grep -n 'return x\[i\];' big.nili | cut -d: -f1)
build panics -O3
./panics 2> said > /dev/null
grep -q "big.nili:$line:" said || fail "a panic on line $line says $(cat said)"
all=$(cached part | wc -l)
{ echo "// a new line"; cat big.nili; } > edited.nili
mv edited.nili big.nili
build moved -O3
./moved 2> said > /dev/null
grep -q "big.nili:$((line + 1)):" said || fail "a panic on line $((line + 1)) says $(cat said)"
made=$(($(cached part | wc -l) - all))
[ $made -le 3 ] || fail "$made new parts for one new line"

# -lm has cc link it. its ld wants a thread local to be one in every part, also in those that never use it
if [ "$(uname -s)" = Linux ]; then
    cached '*' | while read -r f; do rm "$f"; done
    program 400 > big.nili
    # deep is handed a func, so each part that calls it gets a copy, but what calls itself does not go into its callers
    { sed 's/^    return sum + twice(\(.*\), sum % 5);/    if x > 5 { return deep(\1, sum % 5); }\n&/
           s/^func main() {/&\n    print(deep(func(n: int) -> int { return n; }, 9));/' big.nili
      echo 'func deep(f: &func(int) -> int, n: int) -> int { if n == 0 { return 5; } return f(n) + deep(f, n - 1); }'
    } > edited.nili
    mv edited.nili big.nili
    build with_cc -O0 -lm
    [ "$(./with_cc | head -1)" = 50 ] || fail "with_cc prints something else"
    build fast -O3
    [ "$(./fast)" = "$(./with_cc)" ] || fail "fast prints something else"
    if command -v readelf > /dev/null 2>&1; then
        cached part | while read -r f; do readelf -sW "$f" 2> /dev/null; done | awk '
            $8 !~ /^nili\./ { next }
            $4 == "TLS" { local[$8] = 1 }
            $4 == "NOTYPE" { bare[$8] = 1 }
            END { for (name in local) { some = 1; if (name in bare) print name } if (!some) print "no thread local at all" }' > bare
        [ -s bare ] && fail "a part has a name without a type: $(cat bare)"
    fi
fi

# four at once with an empty cache
cached '*' | while read -r f; do rm "$f"; done
program 60 > big.nili
build first
want=$(./first)
cached '*' | while read -r f; do rm "$f"; done
for i in 1 2 3 4; do
    "$nili" build big.nili -o "at_once$i" &
done
wait
for i in 1 2 3 4; do
    same "at_once$i" first
done

# and without a place for a cache
(unset XDG_CACHE_HOME LOCALAPPDATA HOME; "$nili" build big.nili -o no_cache) || fail "does not build without a cache"
same no_cache first

[ $failed = 0 ] && echo "parts tests passed"
exit $failed
