#!/bin/sh
set -eu
nili=${1:-build/nili}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

${CC:-cc} -std=c11 -Wall -Wextra -Werror -c tests/backend/linux_net.c -o "$tmp/net.o"
"$nili" build tests/backend/linux_net.nili -o "$tmp/net" "$tmp/net.o"
timeout -k 1s 10s "$tmp/net"
