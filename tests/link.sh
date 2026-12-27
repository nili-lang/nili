#!/bin/sh
set -eu
# On Linux the built-in linker must explain a failed link even without a C driver.
[ "$(uname -s)" = Linux ] || exit 0
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/unresolved.nili" <<'EOF'
extern func nili_test_missing_external() -> int;
func main() {
    ikwid {
        print(nili_test_missing_external());
    }
}
EOF
# a cached object cut short by a power cut is built again
echo 'func main() { print("whole"); }' > "$tmp/whole.nili"
for size in 0 700; do
    XDG_CACHE_HOME="$tmp/cache" "$nili" build "$tmp/whole.nili" -o "$tmp/whole"
    for f in "$tmp"/cache/nili/*.o; do
        head -c $size "$f" > "$tmp/part" && cp "$tmp/part" "$f"
    done
    XDG_CACHE_HOME="$tmp/cache" "$nili" build "$tmp/whole.nili" -o "$tmp/whole"
    [ "$("$tmp/whole")" = whole ]
done

# libraries are linked without cc: a shared one, a static one with a constructor and an object, by name and by path
if command -v cc > /dev/null 2>&1 && command -v ar > /dev/null 2>&1; then
    echo 'int shared_value(void) { return 40; }' > "$tmp/shared.c"
    echo 'static int ready; __attribute__((constructor)) static void start(void) { ready = 2; }
int static_value(void) { return ready; }' > "$tmp/static.c"
    echo 'int object_value(void) { return 100; }' > "$tmp/object.c"
    mkdir "$tmp/libs"
    cc -shared -fPIC -Wl,-soname,libshared_one.so "$tmp/shared.c" -o "$tmp/libs/libshared_one.so"
    cc -c -fPIC "$tmp/static.c" -o "$tmp/static.o" && ar rcs "$tmp/libs/libstatic_one.a" "$tmp/static.o"
    cc -c -fPIC "$tmp/object.c" -o "$tmp/object.o"
    cat > "$tmp/libs.nili" <<'EOF'
extern func shared_value() -> i32;
extern func static_value() -> i32;
extern func object_value() -> i32;
extern func cos(x: float) -> float;
func main() {
    ikwid {
        print(shared_value() + static_value() + object_value(), cos(0.0));
    }
}
EOF
    # the second time cc has to do it
    for more in "" -Wl,--as-needed; do
        rm -f "$tmp/libs-out"
        "$nili" build "$tmp/libs.nili" -o "$tmp/libs-out" "-L$tmp/libs" -lshared_one -lstatic_one "$tmp/object.o" $more
        [ "$(LD_LIBRARY_PATH="$tmp/libs" "$tmp/libs-out")" = "142 1.0" ] || {
            echo "FAIL a program with libraries $more" >&2
            exit 1
        }
    done
    if "$nili" build "$tmp/libs.nili" -o "$tmp/libs-out" "-L$tmp/libs" -lno_such_library > "$tmp/lost" 2>&1; then
        echo "FAIL a library that is not there" >&2
        exit 1
    fi
    grep -q no_such_library "$tmp/lost"
fi

mkdir "$tmp/no-cc"
status=0
PATH="$tmp/no-cc" "$nili" build "$tmp/unresolved.nili" -o "$tmp/unresolved" \
    > "$tmp/link-error" 2>&1 || status=$?
if [ "$status" -ne 1 ] || ! grep -Fq 'undefined symbol: nili_test_missing_external' "$tmp/link-error" ||
    ! grep -Fq 'no C link driver was found' "$tmp/link-error"; then
    printf 'FAIL unresolved external without cc (exit %s)\n' "$status" >&2
    cat "$tmp/link-error" >&2
    exit 1
fi
printf 'native linker diagnostic tests passed\n'
