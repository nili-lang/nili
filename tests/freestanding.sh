#!/bin/sh
# builds tests/freestanding/kernel.nili with --freestanding, checks it only needs what host.c gives it,
# links it into host.c, which plays the boot loader, and compares what it does with host.out.
# the objects are elf, so only linux links and runs them. macos and windows check the rest

nili=${1:-build/nili}
nm=${NM:-nm}
readelf=${READELF:-readelf}
runs=$([ "$(uname -s)" = Linux ] && echo yes)
dir=tests/freestanding
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
failed=0

"$nili" build $dir/kernel.nili -o "$tmp/kernel.o" --freestanding || exit 1

needs=$("$nm" -u "$tmp/kernel.o" | awk '{print $2}' | sort | tr '\n' ' ')
if [ "$needs" != "exit host_putc " ]; then
    echo "FAIL freestanding: the object needs $needs"
    failed=1
fi

if [ -n "$runs" ]; then
    cc $dir/host.c "$tmp/kernel.o" -o "$tmp/host" || exit 1
    "$tmp/host" > "$tmp/actual"
    echo "exit $?" >> "$tmp/actual"
    if ! cmp -s "$tmp/actual" $dir/host.out; then
        echo "FAIL freestanding:"
        diff $dir/host.out "$tmp/actual"
        failed=1
    fi
fi

# String, Vec, Map and to_string come from the runtime core, which only needs a heap and memory functions.
# floats need the soft float helpers a kernel gets from its compiler runtime, softfloat.c here
"$nili" build $dir/heap.nili -o "$tmp/heap.o" --freestanding || exit 1
extra=$("$nm" -u "$tmp/heap.o" | awk '{print $2}' | LC_ALL=C grep -vxE '__[a-z0-9]+|exit|host_putc|malloc|realloc|free|memcpy|memmove|memset|memcmp')
if [ -n "$extra" ]; then
    echo "FAIL freestanding: heap.o also needs" $extra
    failed=1
fi
if [ -n "$runs" ]; then
    cc $dir/heap_host.c $dir/softfloat.c "$tmp/heap.o" -Wl,--wrap=malloc,--wrap=realloc -o "$tmp/heap" || exit 1
    "$tmp/heap" > "$tmp/actual"
    if ! cmp -s "$tmp/actual" $dir/heap.out; then
        echo "FAIL freestanding heap:"
        diff $dir/heap.out "$tmp/actual"
        failed=1
    fi
    for scenario in text-null vec-null map-null text-sum text-growth c-text vec-size vec-reserve map-size; do
        status=0
        timeout 5 "$tmp/heap" "$scenario" > "$tmp/actual" 2>&1 || status=$?
        if [ "$status" -ne 3 ] || [ "$(cat "$tmp/actual")" != "panic: out of memory" ]; then
            echo "FAIL freestanding allocation $scenario (exit $status):"
            cat "$tmp/actual"
            failed=1
        fi
    done
fi

# globals go to the section they ask for, and text over bytes needs nothing from the kernel but memcmp to compare it
printf '%s\n' 'ikwid func panic(m: str) { }' 'mut stack: [u8; 4096] align(4096) section(".bss.early") = [0; 4096];' \
    'mut name: [u8; 16] section(".data.boot") = "nili";' 'extern mut request: u64 section(".requests") = 5;' \
    'extern func at(i: int) -> u8 { stack[i] += 1; name[i & 15] += 1; return stack[i] + name[i & 15]; }' \
    'extern func same(p: *u8, n: int) -> bool { ikwid { return str_from(p, n) == "nili"; } }' > "$tmp/sections.nili"
"$nili" build "$tmp/sections.nili" -o "$tmp/sections.o" --freestanding || exit 1
"$readelf" -SW "$tmp/sections.o" > "$tmp/sections"
for want in '\.bss\.early  *NOBITS' '\.data\.boot  *PROGBITS' '\.requests  *PROGBITS'; do
    grep -q "$want" "$tmp/sections" || { echo "FAIL freestanding: no section like $want"; failed=1; }
done
needs=$("$nm" -u "$tmp/sections.o" | awk '{print $2}' | tr '\n' ' ')
[ "$needs" = "memcmp " ] || { echo "FAIL freestanding: sections.o needs $needs"; failed=1; }

# atomics, bits and copies are instructions on every cpu, only a copy asks for memmove
printf '%s\n' 'ikwid func panic(m: str) { }' 'SIZE = 8;' 'mut lines: [u16; SIZE * SIZE] = [0; SIZE * SIZE];' \
    'extern func bits(x: u32, y: u64) -> int { return x.count_ones() + y.leading_zeros() + x.trailing_zeros(); }' \
    'extern func turn(x: u64, n: int) -> u64 { return x.swap_bytes().rotate_left(n); }' \
    'extern func take(lock: *u8) { ikwid { while !lock.atomic_cas(0, 1) {} } }' \
    'extern func give(lock: *u8) { ikwid { lock.atomic_store(0); } }' \
    'extern func count(p: *u64) -> u64 { ikwid { return p.atomic_add(1) + p.atomic_swap(2) + p.atomic_load(); } }' \
    'extern func scroll(p: *u16) { lines[..SIZE] = lines[SIZE..2 * SIZE]; ikwid { p.copy_from(p.offset(80), 1920); } }' \
    'extern func first(p: *u8, n: int) -> u8 { ikwid { return slice_from(p, n)[0]; } }' > "$tmp/low.nili"
for arch in x86_64 aarch64 riscv64; do
    "$nili" build "$tmp/low.nili" -o "$tmp/low.o" --freestanding --target $arch || exit 1
    needs=$("$nm" -u "$tmp/low.o" | awk '{print $2}' | tr '\n' ' ')
    [ "$needs" = "memmove " ] || { echo "FAIL freestanding: low.o for $arch needs $needs"; failed=1; }
done

# float text has to come out exactly like printf and strtod of the c library
"$nili" build $dir/floats.nili -o "$tmp/floats.o" --freestanding || exit 1
if [ -n "$runs" ]; then
    cc $dir/floats.c $dir/softfloat.c "$tmp/floats.o" -lm -o "$tmp/floats" || exit 1
    "$tmp/floats" > "$tmp/actual" || { echo "FAIL freestanding floats:"; cat "$tmp/actual"; failed=1; }
fi

# the same kernel for the other cpus, with an instruction only they have
printf 'extern func idle() { ikwid { asm("wfi", ""); } }\n' | cat $dir/heap.nili - > "$tmp/idle.nili"
for arch in aarch64:AArch64 riscv64:RISC-V; do
    "$nili" build "$tmp/idle.nili" -o "$tmp/idle.o" --freestanding --target ${arch%%:*} || exit 1
    if ! LC_ALL=C "$readelf" -h "$tmp/idle.o" | grep -q "Machine: *${arch#*:}"; then
        echo "FAIL freestanding: not an ${arch#*:} object"
        failed=1
    fi
done

# each of these has to fail with its message
expect() {
    printf '%s\n' "$1" > "$tmp/bad.nili"
    if "$nili" build "$tmp/bad.nili" -o "$tmp/bad.o" --freestanding 2> "$tmp/err" || ! grep -qF "$2" "$tmp/err"; then
        echo "FAIL freestanding: expected '$2' for: $1"
        cat "$tmp/err"
        failed=1
    fi
}
expect_for() {
    printf '%s\n' "$2" > "$tmp/bad.nili"
    if "$nili" build "$tmp/bad.nili" -o "$tmp/bad.o" --freestanding --target "$1" 2> "$tmp/err" || ! grep -qF "$3" "$tmp/err"; then
        echo "FAIL freestanding: expected '$3' for $1: $2"
        cat "$tmp/err"
        failed=1
    fi
}
expect 'extern func f() -> int { return 1; }' 'needs an ikwid func panic(message: str)'
expect 'ikwid func panic(m: str) { } extern func f() -> int { s = read_line(); return 1; }' \
    'bad.nili:1:59: error: read_line needs an os, which a freestanding build does not have'
expect 'ikwid func panic(m: str) { } x = 1; print(x);' \
    'bad.nili:1:37: error: print needs an os, which a freestanding build does not have'
expect 'ikwid func panic(m: str) { } extern func f() { r = write_file("a", "b"); }' \
    'error: write_file needs an os'
expect 'ikwid func panic(m: str) { } extern func f() -> int { return arg_count(); }' 'error: arg_count needs an os'
expect 'ikwid func panic(m: str) { } mut b = box(1);' 'nothing that runs code before it starts'
expect 'ikwid func panic(m: str) { } mut s = String.from("a"); extern func f() -> int { return len(s); }' \
    'left to set at start: s'
expect 'ikwid func panic(m: str) { } extern mut x: int section(".bss.x") = 5;' "BSS section '.bss.x' cannot have non-zero bytes"
expect_for x86_64 'ikwid func panic(m: str) { }
extern func f() { ikwid { asm("cli\nbogus", ""); } }' 'bad.nili:2:27: error: invalid instruction mnemonic '"'bogus'"

expect_for x86_64 'ikwid func panic(m: str) { } extern func f() { ikwid { asm("wfi", ""); } }' \
    "invalid instruction mnemonic 'wfi'"
expect_for mips 'ikwid func panic(m: str) { }' 'cannot build a kernel for mips, the targets are x86_64, aarch64 and riscv64'

[ $failed -eq 0 ] && echo "freestanding tests passed"
exit $failed
