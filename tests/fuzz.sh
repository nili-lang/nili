#!/bin/sh
# Check seeded mutations; keep exact failing inputs. FUZZ_TIMEOUT is the per-check limit in seconds.
set -eu
nili=${1:-build/nili}
case $nili in
    /*) ;;
    *) nili=$PWD/$nili;;
esac
seconds=${FUZZ_TIMEOUT:-10}
if ! [ "$seconds" -gt 0 ] 2>/dev/null; then
    echo 'FUZZ_TIMEOUT must be a positive integer in seconds' >&2
    exit 2
fi
host=$(uname -s)
if [ "$host" != Linux ] && [ "${OS:-}" = Windows_NT ]; then
    seconds=0
elif ! timeout -k 1s 1s true >/dev/null 2>&1; then
    if [ "$host" = Linux ]; then
        echo 'Linux mutation tests require timeout with -k support (GNU coreutils)' >&2
        exit 2
    fi
    seconds=0
fi
tmp=$(mktemp -d)
if ! "$nili" build tests/fuzz.nili -o "$tmp/fuzz"; then
    rm -rf "$tmp"
    exit 1
fi
if "$tmp/fuzz" "$nili" "${FUZZ_SEED:-1}" "${FUZZ_ROUNDS:-200}" "$seconds" "$tmp" tests/run/*.nili tests/errors/*.nili examples/*.nili; then
    rm -rf "$tmp"
    exit 0
fi
echo "mutation run retained in $tmp" >&2
exit 1
