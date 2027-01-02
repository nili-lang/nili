# nili build --trace and -O0 say from where the calls came, and the same: trace.sh nili dir
nili=$1
dir=$2
mkdir "$dir" || exit 1
"$nili" build trace.nili -o "$dir/fast" --trace || exit 1
"$nili" build trace.nili -o "$dir/slow" -O0 || exit 1
for what in method deep long func generic show drop await after none; do
    echo "== $what"
    "$dir/fast" $what > "$dir/a" 2>&1
    echo "exit $?"
    cat "$dir/a"
    "$dir/slow" $what > "$dir/b" 2>&1
    cmp "$dir/a" "$dir/b"
done
# how often depends on how big the frames are
"$dir/fast" forever 2>&1 | sed 's/[0-9]* times/many times/'
# without it there is only the place
"$nili" run trace.nili method
echo "exit $?"

# one big enough to be made in parts, where lines count from the start of their function
awk 'BEGIN {
    print "func at(v: &Vec[int], i: int) -> int {\n    return v[i];\n}"
    for (i = 0; i < 400; i++) {
        printf "func f%d(v: &Vec[int], n: int) -> int {\n    mut t = n;\n", i
        for (k = 0; k < 8; k++) printf "    t = t * %d %% 1000 + at(v, t %% 3);\n", i + k + 2
        printf "    return t + %s;\n}\n", i ? "f" (i - 1) "(v, n)" : "at(v, 3 + n)"
    }
    print "func main() {\n    print(f2(&Vec.from([1, 2, 3]), 0), f399(&Vec.from([1, 2, 3]), 1));\n}"
}' > "$dir/big.nili"
for how in --trace -O0; do
    "$nili" build "$dir/big.nili" -o "$dir/big" $how && "$dir/big" 2>&1 | sed 's#[^ ]*/big.nili#big.nili#'
done
