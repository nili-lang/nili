# nili bench: a time for each, one that panics fails, and next to an older run it says what changed
nili=$1
dir=$2
mkdir -p "$dir"
# the way nili is told it on windows
command -v cygpath > /dev/null && dir=$(cygpath -m "$dir")
no_times='s/ *$/ /; s/[0-9][0-9.]* [num]*s /<time> /g; s/[0-9][0-9.]* times/N times/; s/  *$//; s/  */ /g'
"$nili" bench bench.nili > "$dir/out" 2>&1
echo "exit $?"
sed "$no_times" "$dir/out"
"$nili" bench --json bench.nili fib > "$dir/now.json"
sed 's/:[0-9][0-9.e-]*/:N/g' "$dir/now.json"
# as if it had taken a thousand times as long before
sed 's/"ns":/"ns":1000/' "$dir/now.json" > "$dir/old.json"
"$nili" bench --against="$dir/old.json" bench.nili fib | sed "$no_times"
echo '{' > "$dir/bad.json"
"$nili" bench --against="$dir/bad.json" bench.nili fib 2>&1 | sed "s#$dir/##"
