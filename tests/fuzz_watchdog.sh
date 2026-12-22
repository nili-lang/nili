#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"$nili" build tests/fuzz.nili -o "$tmp/fuzz"

# A normal exit 1 without a diagnostic must fail the run, not count as a rejection.
status=0
"$tmp/fuzz" false 23 1 10 "$tmp" tests/fuzz.nili > "$tmp/report" 2>&1 || status=$?
test "$status" -eq 1
grep -Fq 'exit 1: no error diagnostic' "$tmp/report"
cmp "$tmp/case.nili" "$tmp/fuzz-23-0.nili"
mv "$tmp/fuzz-23-0.nili" "$tmp/first.nili"

# The checker receives real input but waits indefinitely instead of returning a check result.
cat > "$tmp/wait" <<'EOF'
#!/bin/sh
exec sleep 60
EOF
chmod +x "$tmp/wait"
status=0
"$tmp/fuzz" "$tmp/wait" 23 1 1 "$tmp" tests/fuzz.nili > "$tmp/report" 2>&1 || status=$?
test "$status" -eq 1
grep -Fq 'exit 124:' "$tmp/report"
cmp "$tmp/case.nili" "$tmp/fuzz-23-0.nili"
cmp "$tmp/first.nili" "$tmp/fuzz-23-0.nili"

status=0
FUZZ_TIMEOUT=0 sh tests/fuzz.sh "$nili" > "$tmp/report" 2>&1 || status=$?
test "$status" -eq 2
grep -Fq 'FUZZ_TIMEOUT must be a positive integer' "$tmp/report"

# On Linux a restricted PATH cannot silently disable the watchdog.
mkdir "$tmp/no-watchdog"
sh_path=$(command -v sh)
ln -s "$("$sh_path" -c 'command -v uname')" "$tmp/no-watchdog/uname"
status=0
PATH="$tmp/no-watchdog" "$sh_path" tests/fuzz.sh "$nili" > "$tmp/report" 2>&1 || status=$?
test "$status" -eq 2
grep -Fq 'Linux mutation tests require timeout' "$tmp/report"
printf 'mutation watchdog and diagnostic tests passed\n'
