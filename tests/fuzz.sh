#!/bin/sh
# feeds the compiler broken copies of the test programs, it has to say what is wrong with each and never crash
# or hang. FUZZ_SEED and FUZZ_ROUNDS change the run, a failing case is kept and its path printed
nili=$(cd "$(dirname "${1:-build/nili}")" && pwd)/$(basename "${1:-build/nili}")
tmp=$(mktemp -d) || exit 1
"$nili" build tests/fuzz.nili -o "$tmp/fuzz" || exit 1
if "$tmp/fuzz" "$nili" "${FUZZ_SEED:-1}" "${FUZZ_ROUNDS:-200}" "$tmp" tests/run/*.nili tests/errors/*.nili examples/*.nili; then
    rm -rf "$tmp"
    exit 0
fi
exit 1
