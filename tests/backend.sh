#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/main.nili" <<'EOF'
import left;
import right;
func main() {}
EOF
extern_error() {
    printf '%s\n' "$2" > "$tmp/left.nili"
    printf '%s\n' "$3" > "$tmp/right.nili"
    status=0
    NO_COLOR=1 "$nili" check "$tmp/main.nili" > "$tmp/actual" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq "right.nili:1:17: error: $1 extern function 'shared'" "$tmp/actual" ||
        ! grep -Eq 'previous declaration at .*/left[.]nili:1' "$tmp/actual"; then
        printf 'FAIL extern ABI conflict (exit %s)\n' "$status" >&2
        cat "$tmp/actual" >&2
        return 1
    fi
}

extern_error 'conflicting C signature for' 'pub extern func shared(value: int) -> int;' 'pub extern func shared(value: float) -> int;'
extern_error 'conflicting C signature for' 'pub extern func shared(value: i8) -> int;' 'pub extern func shared(value: u8) -> int;'
extern_error 'conflicting C signature for' 'pub extern func shared() -> int;' 'pub extern func shared() -> float;'
extern_error 'conflicting C signature for' 'pub extern func shared() -> int;' 'pub extern func shared(value: int) -> int;'
extern_error 'multiple definitions of' 'pub extern func shared() -> int { return 1; }' 'pub extern func shared() -> int { return 2; }'
printf 'extern ABI diagnostic tests passed\n'

"$nili" -l tests/backend/layout.nili > "$tmp/layout.ll"
grep -q '^target datalayout = "' "$tmp/layout.ll"
grep -q '^target triple = "' "$tmp/layout.ll"

mkdir "$tmp/ir" "$tmp/sema"
cp src/ir/ir.nili src/ir/number.nili "$tmp/ir/"
cp src/sema/type.nili "$tmp/sema/"
cp tests/backend/validate_ir.nili "$tmp/validate_ir.nili"
"$nili" run "$tmp/validate_ir.nili"
printf 'IR validation tests passed\n'

# The native C and DWARF harnesses run on Linux. Other hosts run tests/run/threads.nili.
[ "$(uname -s)" = Linux ] || exit 0

${CC:-cc} -std=c11 -pthread -c tests/backend/captures.c -o "$tmp/captures.o"
printf '23\n37\n' > "$tmp/want"
for opt in O0 O3; do
    "$nili" build tests/backend/captures.nili -o "$tmp/$opt" "-$opt" "$tmp/captures.o" -lpthread
    timeout 10 "$tmp/$opt" > "$tmp/actual"
    if ! diff -u "$tmp/want" "$tmp/actual"; then
        printf 'FAIL %s pointer handoff\n' "$opt" >&2
        exit 1
    fi
done
printf 'backend optimization tests passed\n'

cat > "$tmp/left.nili" <<'EOF'
pub extern func abi_letter(word: str) -> i64;
pub extern func abi_basic(n: int) -> int;
EOF
cat > "$tmp/right.nili" <<'EOF'
pub extern func abi_letter(word: *u8) -> int;
pub extern func abi_basic(n: u64) -> u64 { return n + 1; }
EOF
cat > "$tmp/main.nili" <<'EOF'
import left;
import right;
func main() {
    ikwid {
        print(left.abi_letter("a"), right.abi_letter("b".as_ptr()), left.abi_basic(5), right.abi_basic(6));
    }
}
EOF
"$nili" build "$tmp/main.nili" -o "$tmp/compatible" "$tmp/captures.o" -lpthread
"$tmp/compatible" > "$tmp/actual"
printf '97 98 6 7\n' > "$tmp/want"
diff -u "$tmp/want" "$tmp/actual"
printf 'compatible extern linking tests passed\n'

"$nili" build tests/backend/layout.nili -o "$tmp/layout" -O0 -g
"$tmp/layout" > "$tmp/actual"
printf '16 8 17\n9 1 19\n' > "$tmp/want"
diff -u "$tmp/want" "$tmp/actual"
"${DWARFDUMP:-llvm-dwarfdump}" --debug-info "$tmp/layout" > "$tmp/dwarf"
awk '
    /DW_TAG_/ { member = "" }
    /DW_AT_name.*"padded_value"/ { member = "padded" }
    /DW_AT_name.*"packed_value"/ { member = "packed" }
    member != "" && /DW_AT_alignment/ { alignment[member] = $NF }
    member != "" && /DW_AT_data_member_location/ { offset[member] = $NF }
    END {
        if (alignment["padded"] != "(8)" || alignment["packed"] != "(1)" ||
            offset["padded"] != "(0x08)" || offset["packed"] != "(0x01)") {
            printf "FAIL DWARF member layout: padded %s %s, packed %s %s\n",
                alignment["padded"], offset["padded"], alignment["packed"], offset["packed"];
            exit 1;
        }
    }
' "$tmp/dwarf"

for arch in x86_64 aarch64 riscv64; do
    "$nili" build tests/backend/layout_bare.nili -o "$tmp/layout.o" --freestanding --target "$arch"
    "${READELF:-llvm-readelf}" -s "$tmp/layout.o" > "$tmp/symbols"
    awk -v arch="$arch" '
        $8 == "abi_padded" { padded = $3 }
        $8 == "abi_packed" { packed = $3 }
        END {
            if (padded != 16 || packed != 9) {
                printf "FAIL %s aggregate symbols: padded %s, packed %s\n", arch, padded, packed;
                exit 1;
            }
        }
    ' "$tmp/symbols"
done
printf 'target layout and DWARF tests passed\n'
