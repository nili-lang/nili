#!/bin/sh
set -eu
command -v git > /dev/null || exit 0
nili=$(cd "$(dirname "${1:-build/nili}")" && pwd)/$(basename "${1:-build/nili}")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

export XDG_CACHE_HOME="$tmp/cache" LOCALAPPDATA="$tmp/cache"
command -v cygpath > /dev/null && LOCALAPPDATA=$(cygpath -w "$tmp/cache")
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL="$tmp/gitconfig"

mkdir -p "$tmp/repo_a" "$tmp/repo_b" "$tmp/app_a" "$tmp/app_b"
printf 'pub func who() -> str { return "from-a"; }\n' > "$tmp/repo_a/greet.nili"
printf 'pub func who() -> str { return "from-b"; }\n' > "$tmp/repo_b/greet.nili"
(cd "$tmp/repo_a" && git init -q && git add . && git commit -qm a && git tag v1)
(cd "$tmp/repo_b" && git init -q && git add . && git commit -qm b && git tag v1)

url_a="file://$tmp/repo_a"
url_b="file://$tmp/repo_b"
command -v cygpath > /dev/null && url_a="file:///$(cygpath -m "$tmp/repo_a")"
command -v cygpath > /dev/null && url_b="file:///$(cygpath -m "$tmp/repo_b")"

printf 'import greet.greet;\nfunc main() { print(greet.who()); }\n' > "$tmp/app_a/main.nili"
printf 'greet %s v1\n' "$url_a" > "$tmp/app_a/nili.pkg"
printf 'import greet.greet;\nfunc main() { print(greet.who()); }\n' > "$tmp/app_b/main.nili"
printf 'greet %s v1\n' "$url_b" > "$tmp/app_b/nili.pkg"

(cd "$tmp/app_a" && "$nili" get > /dev/null)
(cd "$tmp/app_b" && "$nili" get > /dev/null)

# Delete both origin repositories so builds can only succeed offline from the locked cache.
rm -rf "$tmp/repo_a" "$tmp/repo_b"

out_a=$(cd "$tmp/app_a" && "$nili" run main.nili)
test "$out_a" = "from-a"
out_b=$(cd "$tmp/app_b" && "$nili" run main.nili)
test "$out_b" = "from-b"

# Missing nili.lock fails without attempting to fetch.
cp "$tmp/app_a/nili.lock" "$tmp/app_a.lock.bak"
rm "$tmp/app_a/nili.lock"
status=0
(cd "$tmp/app_a" && "$nili" run main.nili) > "$tmp/got" 2>&1 || status=$?
test "$status" -ne 0
grep -q 'not fetched yet, run nili get' "$tmp/got"
mv "$tmp/app_a.lock.bak" "$tmp/app_a/nili.lock"

# Tampered cached HEAD commit is rejected offline against nili.lock.
commit_a=$(awk '/^greet / {print $3}' "$tmp/app_a/nili.lock")
head_a=$(find "$tmp/cache/nili/pkg/greet" -name HEAD -path "*-${commit_a}/.git/HEAD")
test -f "$head_a"
cp "$head_a" "$tmp/head_a.bak"
printf '0000000000000000000000000000000000000000\n' > "$head_a"
status=0
(cd "$tmp/app_a" && "$nili" run main.nili) > "$tmp/got" 2>&1 || status=$?
test "$status" -ne 0
grep -q 'nili.lock has' "$tmp/got"
mv "$tmp/head_a.bak" "$head_a"

# Changed URL in nili.pkg maps to a different cache key and fails offline.
printf 'greet file://%s/other v1\n' "$tmp" > "$tmp/app_a/nili.pkg"
status=0
(cd "$tmp/app_a" && "$nili" run main.nili) > "$tmp/got" 2>&1 || status=$?
test "$status" -ne 0
grep -q 'not fetched yet, run nili get' "$tmp/got"

echo "package identity tests passed"
