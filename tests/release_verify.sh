#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

ver=$(sed -n 's/^VERSION = "\([^"]*\)";/\1/p' src/main.nili | head -n 1)
test -n "$ver"

# Deterministic repeatability: packaging twice yields identical SHA256SUMS.
python3 scripts/verify_release.py package --compiler "$nili" --out-dir "$tmp/a" --target linux-x86_64
python3 scripts/verify_release.py package --compiler "$nili" --out-dir "$tmp/b" --target linux-x86_64
cmp "$tmp/a/SHA256SUMS" "$tmp/b/SHA256SUMS"

# Positive offline verification + extracted compiler smoke test.
python3 scripts/verify_release.py verify --dir "$tmp/a" --version "$ver" --targets linux-x86_64 --smoke-target linux-x86_64

# Negative 1: wrong version.
if python3 scripts/verify_release.py verify --dir "$tmp/a" --version 9.9.9 --targets linux-x86_64 >/dev/null 2>&1; then
    printf 'expected wrong-version failure\n' >&2
    exit 1
fi

# Negative 2: missing target.
if python3 scripts/verify_release.py verify --dir "$tmp/a" --version "$ver" --targets linux-x86_64,macos-arm64 >/dev/null 2>&1; then
    printf 'expected missing-target failure\n' >&2
    exit 1
fi

# Negative 3: unexpected extra tarball.
cp "$tmp/a/nili-$ver-linux-x86_64.tar.gz" "$tmp/a/extra.tar.gz"
if python3 scripts/verify_release.py verify --dir "$tmp/a" --version "$ver" --targets linux-x86_64 >/dev/null 2>&1; then
    printf 'expected extra-artifact failure\n' >&2
    exit 1
fi
rm "$tmp/a/extra.tar.gz"

# Negative 4: tampered checksum.
sed 's/^[0-9a-f]/0/' "$tmp/b/SHA256SUMS" | sed 's/^00/11/' > "$tmp/bad_sums"
mv "$tmp/bad_sums" "$tmp/b/SHA256SUMS"
if python3 scripts/verify_release.py verify --dir "$tmp/b" --version "$ver" --targets linux-x86_64 >/dev/null 2>&1; then
    printf 'expected tampered-checksum failure\n' >&2
    exit 1
fi

printf 'release verification tests passed\n'
