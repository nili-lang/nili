#!/bin/sh
# tests/lex, parse, check and ir hold small files and one want.txt each, with what -t, -p, -c or -i says about
# every file and its exit code. usage: tests/golden.sh build/nili, and with --update after it writes the want.txt
# files again, read their diff before committing
nili=${1:-build/nili}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
failed=0
cp -r tests/check/lib "$tmp/lib"

for pair in lex:-t parse:-p check:-c ir:-i; do
    dir=tests/${pair%:*}
    for source in $(ls $dir/*.nili | LC_ALL=C sort); do
        echo "== $source"
        NO_COLOR=1 "$nili" ${pair#*:} "$source" 2>&1
        code=$?
        echo "exit $code"
        # what passes the checks must also get through to llvm
        if [ $dir = tests/check ] && [ $code = 0 ]; then
            cp "$source" "$tmp/one.nili"
            grep -q "func main(" "$source" || echo "func main() {}" >> "$tmp/one.nili"
            "$nili" -l "$tmp/one.nili" > "$tmp/ll" 2>&1 || echo "no llvm ir: $(head -n 1 "$tmp/ll")"
        fi
    done > "$tmp/got"
    if [ "$2" = --update ]; then
        cp "$tmp/got" "$dir/want.txt"
    elif ! cmp -s "$tmp/got" "$dir/want.txt"; then
        echo "FAIL $dir:"
        diff "$dir/want.txt" "$tmp/got" | head -20
        failed=1
    fi
done

token_error() {
    file="$tmp/$1.nili"
    at=$2
    status=0
    NO_COLOR=1 "$nili" -t "$file" > "$tmp/token.lex" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -aq "^$at ERROR " "$tmp/token.lex"; then
        echo "FAIL $1: expected a lexical error at $at (exit $status)"
        cat "$tmp/token.lex"
        failed=1
    fi
    for mode in -p check; do
        status=0
        NO_COLOR=1 "$nili" "$mode" "$file" > "$tmp/token.diag" 2>&1 || status=$?
        if [ "$status" -ne 1 ] || ! grep -aFq "${file##*/}:$at: error: invalid token" "$tmp/token.diag"; then
            echo "FAIL $1 ($mode): expected a source diagnostic at $at (exit $status)"
            cat "$tmp/token.diag"
            failed=1
        fi
    done
}

# These inputs end exactly at the escape unless a physical newline is requested.
format_error() {
    printf '%s' "$2" > "$tmp/$1.nili"
    token_error "$1" 1:5
}

format_error format_text 's = f"tail\'
format_error format_quote 's = f"{"tail\'
format_error format_char "s = f\"{'\\"
format_error format_unicode 's = f"\u{20'
format_error format_unicode_before_quote 's = f"\u{20"'
format_error format_before_newline 's = f"tail\
next";'

printf 'func main() {}\000not_nili\n' > "$tmp/nul_after_code.nili"
token_error nul_after_code 1:15
printf 'func main() {} // a\000b\n' > "$tmp/nul_in_comment.nili"
token_error nul_in_comment 1:20
printf '\000' > "$tmp/nul_only.nili"
token_error nul_only 1:1

# The first failed token can also be the next declaration. Forward progress and the
# diagnostic cap must both hold even when the same declaration form repeats.
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do
    printf 'func f%s()\n' "$i"
done > "$tmp/recovery_cap.nili"
status=0
NO_COLOR=1 "$nili" -p "$tmp/recovery_cap.nili" > "$tmp/recovery.diag" 2>&1 || status=$?
if [ "$status" -ne 1 ] ||
   [ "$(grep -c 'error: ' "$tmp/recovery.diag")" -ne 10 ] ||
   ! grep -Fq 'recovery_cap.nili:11:1: error:' "$tmp/recovery.diag"; then
    echo "FAIL parser recovery diagnostic cap (exit $status)"
    cat "$tmp/recovery.diag"
    failed=1
fi

awk 'BEGIN { for (i = 0; i < 40000; ++i) print "// detail"; print "func main() {}"; }' > "$tmp/comments.nili"
if ! "$nili" -t "$tmp/comments.nili" > "$tmp/comments.lex" ||
    ! grep -q '^40001:1 KW_FUNC ' "$tmp/comments.lex"; then
    echo "FAIL lexer lost its position after a long comment run"
    failed=1
fi

nested_input() {
    awk -v n="$2" -v before="$3" -v opening="$4" -v closing="$5" -v after="$6" 'BEGIN {
        printf "%s", before;
        for (i = 0; i < n; ++i) printf "%s", opening;
        for (i = 0; i < n; ++i) printf "%s", closing;
        print after;
    }' > "$tmp/$1.nili"
}
depth_error() {
    status=0
    NO_COLOR=1 "$nili" -p "$tmp/$1.nili" > "$tmp/depth.diag" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq 'error: syntax nesting exceeds the parser limit' "$tmp/depth.diag"; then
        echo "FAIL $1: expected a syntax nesting error (exit $status)"
        cat "$tmp/depth.diag"
        failed=1
    fi
}

nested_input unary_limit 252 'func main() { print(' '!' '' 'true); }'
if ! "$nili" -p "$tmp/unary_limit.nili" > "$tmp/depth.ast"; then
    echo "FAIL unary syntax at the nesting limit"
    failed=1
fi
nested_input unary_overflow 253 'func main() { print(' '!' '' 'true); }'
depth_error unary_overflow
nested_input type_overflow 400 'type Deep = ' '*' '' 'int;'
depth_error type_overflow
nested_input block_overflow 400 'func main() {' '{' '}' '}'
depth_error block_overflow
nested_input conditional_overflow 400 'func main() { ' 'if true {} else ' '' '{} }'
depth_error conditional_overflow
nested_input choice_overflow 400 'func main() { print(' 'if true { 1 } else ' '' '{ 0 }); }'
depth_error choice_overflow
awk 'BEGIN { printf "func main() { print("; for (i = 0; i < 400; ++i) printf "(";
             printf "1"; for (i = 0; i < 400; ++i) printf ")"; print "); }" }' > "$tmp/paren_overflow.nili"
depth_error paren_overflow

value_match() {
    awk -v outer="$2" -v inner="$3" 'BEGIN {
        print "func main() { value = 1000; match value {";
        for (i = 0; i < outer; ++i) print i, "=> { print(0); }";
        if (inner > 0) {
            print "_ => { match value {";
            for (i = 0; i < inner; ++i) print i, "=> { print(0); }";
            print "_ => { print(42); } } }";
        } else print "_ => { print(42); }";
        print "} print(value); }";
    }' > "$tmp/$1.nili"
}
value_match value_arms_limit 251 0
if ! "$nili" build "$tmp/value_arms_limit.nili" -o "$tmp/value_arms" ||
    [ "$("$tmp/value_arms")" != "$(printf '42\n1000')" ]; then
    echo "FAIL native value match within the nesting budget"
    failed=1
fi
# arms do not nest, so there may be any number of them
value_match many_arms 1000 1000
"$nili" -c "$tmp/many_arms.nili" || { echo "FAIL a match with many arms"; failed=1; }

expression_depth_error() {
    input=$1
    shift
    status=0
    if [ "$1" = build ]; then
        NO_COLOR=1 "$nili" build "$tmp/$input.nili" -o "$tmp/too_deep" > "$tmp/expr.diag" 2>&1 || status=$?
    else
        NO_COLOR=1 "$nili" "$1" "$tmp/$input.nili" > "$tmp/expr.diag" 2>&1 || status=$?
    fi
    if [ "$status" -ne 1 ] ||
        ! grep -Fq 'error: expression tree exceeds the parser depth limit' "$tmp/expr.diag"; then
        echo "FAIL $input ($*): expected an expression depth error (exit $status)"
        cat "$tmp/expr.diag"
        failed=1
    fi
}

nested_input infix_limit 254 'func main() { print(1' ' + 1' '' '); }'
if ! "$nili" build "$tmp/infix_limit.nili" -o "$tmp/infix" || [ "$("$tmp/infix")" != 255 ]; then
    echo "FAIL native infix at the expression depth limit"
    failed=1
fi
nested_input infix_overflow 256 'func main() { print(1' ' + 1' '' '); }'
nested_input postfix_overflow 256 'func main() { print(a' '.b' '' '); }'
nested_input mixed_overflow 254 'func main() { print(a[0]' '.b' '' ' + 1); }'
for input in infix_overflow postfix_overflow mixed_overflow; do
    for mode in -p check -i build; do
        expression_depth_error "$input" "$mode"
    done
done

awk 'BEGIN { print "func main() {";
             for (i = 0; i < 512; ++i) print "print(1);";
             print "}" }' > "$tmp/wide.nili"
if ! "$nili" check "$tmp/wide.nili" > "$tmp/wide.diag" 2>&1; then
    echo "FAIL a wide body should not consume expression depth"
    cat "$tmp/wide.diag"
    failed=1
fi

[ $failed -eq 0 ] && echo "golden tests passed"
exit $failed
