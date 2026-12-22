#!/bin/sh
set -eu
[ "$(uname -s)" = Linux ] || exit 0
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

${CC:-cc} -std=c11 -pthread -c tests/backend/thread_attrs.c -o "$tmp/attrs.o"
"$nili" build tests/backend/thread_attrs.nili -o "$tmp/attrs" "$tmp/attrs.o" -lpthread \
    -Wl,--wrap=sysconf,--wrap=pthread_attr_init,--wrap=pthread_attr_setstacksize,--wrap=pthread_create,--wrap=pthread_attr_destroy

for scenario in I:I S:ISD C:ISCD pass:ISCD; do
    printf '0\n1\n2\n3\n4\n5\n%s\n' "${scenario#*:}" > "$tmp/want"
    NILI_TEST_ATTR_FAILURE="${scenario%:*}" timeout 10 "$tmp/attrs" > "$tmp/actual"
    diff -u "$tmp/want" "$tmp/actual"
done
printf 'pthread attribute lifetime tests passed\n'
