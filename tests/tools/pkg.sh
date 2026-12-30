# nili get and an import from a package, with a local repo as the package. $1 is nili, $2 a directory to work in
nili=$1
cd "$2" || exit 1
export XDG_CACHE_HOME="$2/cache" LOCALAPPDATA="$2/cache"
command -v cygpath > /dev/null && LOCALAPPDATA=$(cygpath -w "$2/cache")
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL="$2/gitconfig"
mkdir -p lib/util app
printf 'import util.words;\n\npub func hello(name: str) -> String {\n    return words.join("hello", name);\n}\n' > lib/greet.nili
printf 'pub func join(a: str, b: str) -> String {\n    return f"{a}, {b}";\n}\n' > lib/util/words.nili
(cd lib && git init -q && git add . && git commit -qm one && git tag v1) || exit 1
url="file://$2/lib"
command -v cygpath > /dev/null && url="file:///$(cygpath -m "$2/lib")"
printf 'import greet.greet;\n\nfunc main() {\n    print(greet.hello("nili"));\n}\n' > app/main.nili
printf '# packages\ngreet %s v1\n' "$url" > app/nili.pkg
cd app
"$nili" run main.nili
echo "exit $?"
"$nili" get
echo "exit $?"
sed "s# file:.*/lib# <url>#" nili.lock
"$nili" run main.nili
echo "exit $?"
# the tag moves to another commit: nili get refuses it and leaves the cache as it was
(cd ../lib && echo "// two" >> greet.nili && git commit -qam two && git tag -f v1 > /dev/null)
rm -rf ../cache
"$nili" get
echo "exit $?"
"$nili" run main.nili
echo "exit $?"
printf 'greet\n' > nili.pkg
"$nili" run main.nili
