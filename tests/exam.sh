#!/bin/sh
# what a compiler has to do before it is released. both 0.8.3 and 0.8.4 could not build the next compiler on ubuntu, and
# that showed only once they were out.
# usage: tests/exam.sh build/nili [-Ldir -lname...], the flags that link libLLVM
nili=${1:-build/nili}
shift
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

fail() {
    echo "FAIL exam: $1"
    exit 1
}

# whether the parts that were just made have a name old ld may stop at
names() {
    [ "$(uname -s)" = Linux ] || return 0
    bare=$(sh tests/bare_names.sh "$tmp/cache")
    [ -z "$bare" ] || fail "a part of $1 has a name without a type: $bare"
}
XDG_CACHE_HOME=$tmp/cache
export XDG_CACHE_HOME

# the next compiler is built by this one, at -O0 like in the Makefile
for level in -O0 -O3; do
    "$nili" build src/main.nili -o "$tmp/next" $level "$@" || fail "it cannot build the compiler at $level"
    [ $level != -O0 ] || names "the compiler"
    "$tmp/next" run examples/hello.nili > "$tmp/hello" || fail "the compiler it builds at $level does not work"
    head -1 "$tmp/hello" | grep -q '^hello' || fail "a program of the compiler it builds at $level prints something else"
done

# only big programs are compiled in parts, and the tests are small. so they go through a compiler that takes each program
# for a big one, and every function for a part
mkdir "$tmp/tiny"
cp -R src std runtime docs skills "$tmp/tiny/"
split=$tmp/tiny/src/codegen/split.nili
sed 's/^SPLIT_FROM = .*/SPLIT_FROM = 0;/; s/^PART_MIN = .*/PART_MIN = 1;/; s/^PART_MAX = .*/PART_MAX = 1;/; s/^HOME_SIZE = .*/HOME_SIZE = 0;/' \
    src/codegen/split.nili > "$split"
[ "$(diff src/codegen/split.nili "$split" | grep -c '^>')" = 4 ] || fail "the limits in split.nili have other names now"
# so that it does not take the parts of the other
sed 's/^pub BUILD = "/&tiny/' src/codegen/runtime_text.nili > "$tmp/tiny/src/codegen/runtime_text.nili"
"$nili" build "$tmp/tiny/src/main.nili" -o "$tmp/tiny/nili" "$@" || fail "it cannot build the compiler with tiny parts"

for level in 0 3; do
    cat > "$tmp/tiny/O$level" <<END
#!/bin/sh
[ "\$1" = build ] && set -- "\$@" -O$level
exec "$tmp/tiny/nili" "\$@"
END
    chmod +x "$tmp/tiny/O$level"
    EXAM=$level sh tests/run.sh "$tmp/tiny/O$level" > "$tmp/O$level.log" 2>&1 &
done
wait
for level in 0 3; do
    if ! grep -q '^run tests passed' "$tmp/O$level.log"; then
        grep -v 'warning\|^ *|\|^ *=\|^ *[0-9]* |' "$tmp/O$level.log"
        fail "the tests do not pass in parts at -O$level"
    fi
done

# and all of them once more linked by cc, whose ld is pickier than lld. the parts are in the cache by now
for source in tests/run/*.nili; do
    case $(basename "$source" .nili) in
    asm | module_asm | asm_outputs) [ "$(uname -m)" = x86_64 ] || continue ;;
    esac
    "$tmp/tiny/nili" build "$source" -o "$tmp/linked" -O0 -lm > "$tmp/said" 2>&1 || {
        cat "$tmp/said"
        fail "cc does not link $source"
    }
done
names "the tests"
echo "the exam is passed"
