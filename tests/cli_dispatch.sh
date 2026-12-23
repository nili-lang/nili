#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/args.nili" <<'EOF'
func main() {
    for i in 1..arg_count() {
        print(arg(i));
    }
}
EOF
for args in build_options freestanding linker; do
    case $args in
        build_options) set -- --plain -O0 -g;;
        freestanding) set -- --one --two --freestanding --target riscv64;;
        linker) set -- --plain --more -Ldoes-not-exist -lunavailable_nili_test;;
    esac
    "$nili" run "$tmp/args.nili" "$@" > "$tmp/got"
    printf '%s\n' "$@" > "$tmp/want"
    diff -u "$tmp/want" "$tmp/got"
done
for option in -O4 --freestanding -l --march=foo; do
    set -- "$option"
    if [ "$option" = --freestanding ]; then
        set -- "$@" --invalid
    fi
    status=0
    "$nili" build "$tmp/args.nili" -o "$tmp/no-build" "$@" > "$tmp/got" 2>&1 || status=$?
    test "$status" -eq 1
    grep -q '^usage: nili' "$tmp/got"
    test ! -e "$tmp/no-build"
done

"$nili" build "$tmp/args.nili" -o "$tmp/native" --march=native
"$tmp/native" a b > "$tmp/got"
printf 'a\nb\n' > "$tmp/want"
diff -u "$tmp/want" "$tmp/got"

status=0
"$nili" > "$tmp/got" 2>&1 || status=$?
test "$status" -eq 1
grep -q '^usage: nili' "$tmp/got"

for flags in '' --check; do
    status=0
    "$nili" fmt ${flags:+'--check'} > "$tmp/got" 2>&1 || status=$?
    test "$status" -eq 2
    grep -Fq 'expected at least one file' "$tmp/got"
done

cat > "$tmp/cases.nili" <<'EOF'
func
main ( ) { print("original main"); }
func nili_test_entry() { print("user entry name"); }
// func test_comment() {}
    func test_indented() { main(); }
pub func test_spaced (
) {
    nili_test_entry();
}
func test_parameter(a: int) { print(a); }
func test_generic[T]() {}
EOF
"$nili" test --json "$tmp/cases.nili" > "$tmp/got"
grep -Fq '"name":"test_indented","ok":true,"code":0,"stdout":"original main\n"' "$tmp/got"
grep -Fq '"name":"test_spaced","ok":true,"code":0,"stdout":"user entry name\n"' "$tmp/got"
if grep -Eq '"name":"test_(comment|parameter|generic)"' "$tmp/got"; then
    cat "$tmp/got" >&2
    exit 1
fi
printf '%s\n' 'func test_bad(' > "$tmp/bad.nili"
status=0
"$nili" test --json "$tmp/bad.nili" > "$tmp/got" || status=$?
test "$status" -eq 1
grep -Fq '"line":2,"column":1' "$tmp/got"
grep -Fq '"tests":[]' "$tmp/got"
printf 'CLI argument and test discovery tests passed\n'
