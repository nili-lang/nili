#!/bin/sh
# builds tests/freestanding/kernel.nili with --freestanding, checks it only needs what host.c gives it,
# links it into host.c, which plays the boot loader, and compares what it does with host.out

nili=${1:-build/nili}
dir=tests/freestanding
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
failed=0

"$nili" build $dir/kernel.nili -o "$tmp/kernel.o" --freestanding || exit 1

needs=$(nm -u "$tmp/kernel.o" | awk '{print $2}' | sort | tr '\n' ' ')
if [ "$needs" != "exit host_putc " ]; then
    echo "FAIL freestanding: the object needs $needs"
    failed=1
fi

cc $dir/host.c "$tmp/kernel.o" -o "$tmp/host" || exit 1
"$tmp/host" > "$tmp/actual"
echo "exit $?" >> "$tmp/actual"
if ! cmp -s "$tmp/actual" $dir/host.out; then
    echo "FAIL freestanding:"
    diff $dir/host.out "$tmp/actual"
    failed=1
fi

# each of these has to fail with its message
expect() {
    printf '%s\n' "$1" > "$tmp/bad.nili"
    if "$nili" build "$tmp/bad.nili" -o "$tmp/bad.o" --freestanding 2> "$tmp/err" || ! grep -qF "$2" "$tmp/err"; then
        echo "FAIL freestanding: expected '$2' for: $1"
        cat "$tmp/err"
        failed=1
    fi
}
expect 'extern func f() -> int { return 1; }' 'needs an ikwid func panic(message: str)'
expect 'ikwid func panic(m: str) { } extern func f() -> int { s = String.from("a"); return len(s); }' \
    'needs nili_string_from from the runtime'
expect 'ikwid func panic(m: str) { } x = 1; print(x);' 'needs printf from the runtime'
expect 'ikwid func panic(m: str) { } mut b = box(1);' 'nothing that runs code before it starts'
expect 'ikwid func panic(m: str) { }
extern func f() { ikwid { asm("cli\nbogus", ""); } }' 'bad.nili:2:27: error: invalid instruction mnemonic '"'bogus'"

[ $failed -eq 0 ] && echo "freestanding tests passed"
exit $failed
