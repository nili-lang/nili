#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/boot.nili" <<'EOF'
import std.os;
pub setting = os.env("NILI_CAPS_SETUP");
EOF
cat > "$tmp/main.nili" <<'EOF'
import boot;
import std.os;
source = read_file("not-read-by-analysis");
func unused() { os.shell("exit 99"); }
func main() { print(source, boot.setting); }
EOF
status=0
"$nili" caps --json --deny environment "$tmp/main.nili" > "$tmp/actual" || status=$?
test "$status" -eq 1
grep -Fq '"ok":false' "$tmp/actual"
grep -Fq '"what":"files","denied":false,"calls":"<startup> -> read_file"' "$tmp/actual"
grep -Fq '"what":"environment","denied":true,"calls":"<startup> -> os.env"' "$tmp/actual"
grep -Fq 'boot.nili","line":2' "$tmp/actual"
if grep -Fq '"what":"programs"' "$tmp/actual"; then
    echo 'unused function was reported as reachable' >&2
    exit 1
fi

printf '%s\n' 'value = read_file("not-read-by-analysis");' > "$tmp/only_top.nili"
"$nili" caps "$tmp/only_top.nili" > "$tmp/actual"
grep -Fq '<startup> -> read_file' "$tmp/actual"

cat > "$tmp/generic.nili" <<'EOF'
import std.os;
func inspect[T](value: T) {
    if owns_memory(T) {
        print(os.env("NILI_CAPS_SETUP"));
    }
}
func main() { inspect(String.new()); inspect(7); }
EOF
"$nili" caps --json "$tmp/generic.nili" > "$tmp/actual"
grep -Fq '"what":"environment","denied":false,"calls":"main -> inspect -> os.env"' "$tmp/actual"

printf '%s\n' 'func main() { print(undefined); }' > "$tmp/invalid.nili"
status=0
"$nili" caps --json "$tmp/invalid.nili" > "$tmp/actual" || status=$?
test "$status" -eq 1
grep -Fq '"ok":false,"errors":[' "$tmp/actual"
grep -Fq "undefined name 'undefined'" "$tmp/actual"
if grep -Fq '"caps":[' "$tmp/actual"; then
    echo 'incomplete analysis returned a capability report' >&2
    exit 1
fi
printf 'startup capability tests passed\n'
