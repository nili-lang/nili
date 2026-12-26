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
