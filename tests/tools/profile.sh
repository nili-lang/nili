# nili profile: the program does what it always does, and the places where it was are in the report
nili=$1
dir=$2
mkdir -p "$dir"
"$nili" profile --stacks="$dir/stacks" profile.nili a b 2> "$dir/report"
echo "exit $?"
for way in "main;busy;spin" "main;lazy;time.sleep" "spin" "nili_"; do
    if grep -q "$way" "$dir/stacks"; then echo "seen $way"; else echo "not seen $way"; fi
done
# windows only looks every 16 ms
awk '/^main;busy;spin/ { n += $NF } END { print (n > 5) ? "often" : "seldom" }' "$dir/stacks"
grep -c "%.* ms .*% .* ms  main$" "$dir/report"
"$nili" profile --json profile.nili 2>&1 > /dev/null | sed 's/"functions.*//; s/[0-9][0-9.]*/N/g'
echo
"$nili" profile bad.nili > /dev/null 2>&1
echo "exit $?"
