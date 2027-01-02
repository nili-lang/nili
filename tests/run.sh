#!/bin/sh
# builds every tests/run/*.nili, runs it and compares stdout, the exit code and any stderr with the .out file.
# an optional .in file is its stdin, an optional .args file its arguments where $tmp is a scratch directory.
# examples/*.nili are the same, except one without a .out only has to build. EXAM is the level they are built at

nili=${1:-build/nili}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
failed=0

# a c compiler that always fails comes first, so a build that needs one shows. nili links these programs by itself
mkdir "$tmp/nocc"
printf '#!/bin/sh\necho "this build used cc" >&2\nexit 1\n' > "$tmp/nocc/cc"
chmod +x "$tmp/nocc/cc"
printf '@echo this build used clang 1>&2\r\n@exit /b 1\r\n' > "$tmp/nocc/clang.cmd"
plain=$PATH

for source in tests/run/*.nili examples/*.nili; do
    base=${source%.nili}
    name=$(basename "$base")
    exe="$tmp/$(echo "$base" | tr / _)"
    # their asm is x86_64
    if { [ "$name" = asm ] || [ "$name" = module_asm ] || [ "$name" = asm_outputs ]; } && [ "$(uname -m)" != x86_64 ]; then
        continue
    fi
    # its asm function takes the argument in rdi, windows passes it in rcx
    if [ "$name" = module_asm ] && [ "$OS" = Windows_NT ]; then
        continue
    fi

    # -O0 does not turn a call at the end into a jump, tests/exam.sh runs these with it
    [ "$name" = tail_call ] && [ "$EXAM" = 0 ] && continue

    PATH="$tmp/nocc:$plain"
    # write is not in the c library of windows under this name, so there it goes through clang
    [ "$name" = extern ] && [ "$OS" = Windows_NT ] && PATH=$plain
    "$nili" build "$source" -o "$exe" ${EXAM:+-O$EXAM}
    built=$?
    PATH=$plain
    if [ $built != 0 ]; then
        echo "FAIL $name: build failed"
        failed=1
        continue
    fi
    [ -f "$base.out" ] || continue

    input=/dev/null
    [ -f "$base.in" ] && input="$base.in"
    set --
    [ -f "$base.args" ] && eval "set -- $(cat "$base.args")"

    "$exe" "$@" < "$input" > "$exe.actual" 2> "$exe.stderr"
    echo "exit $?" >> "$exe.actual"

    # a panic says where its calls came from at -O0, tests/tools/trace.sh looks at that
    if [ "$EXAM" = 0 ]; then
        sed '/^  in /d; /^  from .*:[0-9]*:[0-9]* in /d; /^  \.\.\. [0-9]* more$/d' "$exe.stderr" > "$exe.own"
        mv "$exe.own" "$exe.stderr"
    fi
    if [ -s "$exe.stderr" ]; then
        echo "stderr:" >> "$exe.actual"
        cat "$exe.stderr" >> "$exe.actual"
    fi

    if ! cmp -s "$exe.actual" "$base.out"; then
        echo "FAIL $name:"
        diff "$base.out" "$exe.actual"
        failed=1
    fi
done

# link inputs of the program's own go through cc
"$nili" build examples/hello.nili -o "$tmp/with_cc" -lm && "$tmp/with_cc" > "$tmp/with_cc.out" &&
    head -1 "$tmp/with_cc.out" | grep -q '^hello' || { echo "FAIL build with -lm"; failed=1; }

# nili run builds, runs with the args and stdin, gives the exit code and leaves nothing behind in TMPDIR
printf 'func main() -> int {\n    print(arg(1), read_line().unwrap_or(String.new()));\n    return 7;\n}\n' > "$tmp/run.nili"
mkdir "$tmp/t"
got=$(echo in | TMPDIR="$tmp/t" "$nili" run "$tmp/run.nili" "a b"; echo "exit $?")
if [ "$got" != "a b in
exit 7" ] || [ -n "$(ls "$tmp/t")" ]; then
    echo "FAIL nili run: $got"
    ls "$tmp/t"
    failed=1
fi

# only -O3 looks that deep, this took all the memory once
{ "$nili" build tests/run/wide_types.nili -o "$tmp/wide" -O3 && "$tmp/wide"; echo "exit $?"; } | cmp -s - tests/run/wide_types.out ||
    { echo "FAIL wide_types at -O3"; failed=1; }

# the runtime is compiled once into the cache and linked from there, an -O0 build behaves the same
for round in 1 2; do
    got=$(XDG_CACHE_HOME="$tmp/cache" "$nili" build "$tmp/run.nili" -o "$tmp/fast" -O0 && echo x | "$tmp/fast" y; echo "exit $?")
    # windows keeps it in %LOCALAPPDATA%, which the test leaves alone
    cached=1
    [ "$OS" = Windows_NT ] || cached=$(ls "$tmp/cache/nili" | grep -c '^nili-runtime-.*\.o$')
    if [ "$got" != "y x
exit 7" ] || [ "$cached" != 1 ]; then
        echo "FAIL runtime cache, round $round: $got"
        ls "$tmp/cache/nili"
        failed=1
    fi
done

# the program object is cached too: a second build of the same file links the cached object and leaves
# nothing in the temp directory, and changing the file makes a new object with the new output
if [ "$OS" != Windows_NT ]; then
    printf 'func main() { print(1); }\n' > "$tmp/objcache.nili"
    mkdir "$tmp/objtmp" "$tmp/objhome"
    XDG_CACHE_HOME="$tmp/objhome" TMPDIR="$tmp/objtmp" "$nili" build "$tmp/objcache.nili" -o "$tmp/objfast" >/dev/null
    XDG_CACHE_HOME="$tmp/objhome" TMPDIR="$tmp/objtmp" "$nili" build "$tmp/objcache.nili" -o "$tmp/objfast" >/dev/null
    objects=$(ls "$tmp/objhome/nili" | grep -c '^nili-object-.*\.o$')
    if [ "$objects" != 1 ] || [ -n "$(ls "$tmp/objtmp")" ]; then
        echo "FAIL program object cache: $objects objects, temp leftovers:"
        ls "$tmp/objtmp"
        failed=1
    fi
    printf 'func main() { print(2); }\n' > "$tmp/objcache.nili"
    XDG_CACHE_HOME="$tmp/objhome" TMPDIR="$tmp/objtmp" "$nili" build "$tmp/objcache.nili" -o "$tmp/objfast" >/dev/null
    objects=$(ls "$tmp/objhome/nili" | grep -c '^nili-object-.*\.o$')
    got=$("$tmp/objfast")
    if [ "$objects" != 2 ] || [ "$got" != 2 ]; then
        echo "FAIL program object cache after a change: $objects objects, printed $got"
        failed=1
    fi
fi

# nili fmt lays a messy file out the same way every time, and --check says when one is not laid out
cp tests/fmt/messy.nili "$tmp/messy.nili"
"$nili" fmt --check "$tmp/messy.nili" 2>/dev/null && { echo "FAIL fmt --check passed a messy file"; failed=1; }
"$nili" fmt "$tmp/messy.nili" && cmp -s "$tmp/messy.nili" tests/fmt/messy.want || { echo "FAIL fmt output"; diff tests/fmt/messy.want "$tmp/messy.nili"; failed=1; }
for f in bom only_comment step patterns comments_block; do
    cp tests/fmt/$f.nili "$tmp/$f.nili"
    "$nili" fmt "$tmp/$f.nili" && cmp -s "$tmp/$f.nili" tests/fmt/$f.want || { echo "FAIL fmt of $f"; failed=1; }
done
"$nili" fmt --check "$tmp/messy.nili" tests/fmt/messy.want || { echo "FAIL fmt is not stable"; failed=1; }
# letters that are not utf-8 are not replaced
cp tests/errors/not_utf8.nili "$tmp/page.nili"
"$nili" fmt "$tmp/page.nili" 2> /dev/null && { echo "FAIL fmt took a file that is not utf-8"; failed=1; }
cmp -s "$tmp/page.nili" tests/errors/not_utf8.nili || { echo "FAIL fmt changed a file that is not utf-8"; failed=1; }
# -o with the name of a source keeps the source
cp tests/fmt/bom.want "$tmp/kept.nili"
"$nili" build "$tmp/kept.nili" -o "$tmp/kept.nili" 2> /dev/null && { echo "FAIL build wrote over its source"; failed=1; }
cmp -s "$tmp/kept.nili" tests/fmt/bom.want || { echo "FAIL build changed its source"; failed=1; }
cp tests/fmt/messy.nili "$tmp/last.nili"
"$nili" fmt "$tmp/last.nili" --check 2> /dev/null && { echo "FAIL fmt --check at the end"; failed=1; }
cmp -s "$tmp/last.nili" tests/fmt/messy.nili || { echo "FAIL fmt --check at the end changed the file"; failed=1; }

# nili lsp answers an editor
if command -v python3 > /dev/null; then
    for t in lsp lsp_names; do
        python3 tests/$t.py "$nili" || { echo "FAIL $t"; failed=1; }
    done
fi

[ "$failed" -eq 0 ] && echo "run tests passed"
exit "$failed"
