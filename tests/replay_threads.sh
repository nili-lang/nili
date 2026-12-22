#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/clock.nili" <<'EOF'
import std.os;
func main() { print(os.now_ms()); }
EOF
"$nili" build "$tmp/clock.nili" -o "$tmp/clock"
for payload in 'C' 'C1' 'C:0' 'Cx:0' 'C10:0' 'C9223372036854775808:0' 'C1:x' 'C19:9223372036854775808'; do
    printf 'nili recording 1\n%s' "$payload" > "$tmp/tape"
    status=0
    NILI_REPLAY="$tmp/tape" "$tmp/clock" > "$tmp/actual" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq 'error: the program asked for its input number 1' "$tmp/actual"; then
        printf 'FAIL replay framing for %s (exit %s)\n' "$payload" "$status" >&2
        cat "$tmp/actual" >&2
        exit 1
    fi
done
printf 'nili recording 1\nC1:0T20:-9223372036854775808' > "$tmp/tape"
NILI_REPLAY="$tmp/tape" "$tmp/clock" > "$tmp/actual"
printf '%s\n' '-9223372036854775808' > "$tmp/want"
diff -u "$tmp/want" "$tmp/actual"
printf 'replay framing tests passed\n'

# The pthread linker wrapper is Linux-specific.
[ "$(uname -s)" = Linux ] || exit 0
${CC:-cc} -std=c11 -pthread -c tests/backend/replay_threads.c -o "$tmp/threads.o"
"$nili" build tests/backend/replay_threads.nili -o "$tmp/threads" "$tmp/threads.o" -lpthread -Wl,--wrap=pthread_mutex_unlock
printf 'nili recording 1\nC1:0V5:firstV6:second' > "$tmp/tape"
NILI_REPLAY="$tmp/tape" timeout 10 "$tmp/threads" > "$tmp/actual"
printf 'first\nsecond\n' > "$tmp/want"
diff -u "$tmp/want" "$tmp/actual"
printf 'replay worker tests passed\n'
