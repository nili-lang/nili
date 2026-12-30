# nili add and nili search with a local list and local repos. $1 is nili, $2 a directory to work in
nili=$1
mkdir -p "$2" && cd "$2" || exit 1
export XDG_CACHE_HOME="$2/cache" LOCALAPPDATA="$2/cache"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL="$2/gitconfig" LC_ALL=C
# a path of windows has no / in front
case $2 in /*) here=file://$2 ;; *) here=file:///$2 ;; esac
export NILI_PACKAGES="$here/list"

say() {
    echo "> $*"
    "$@"
    echo "exit $?"
}

repo() {
    (cd "$1" && git init -q && git add . && git commit -qm one)
}
mkdir -p list words shout bare other/words app
printf 'pub func join(a: str, b: str) -> String { return f"{a}, {b}"; }\n' > words/words.nili
repo words
# 10 is newer than 9, and neither an rc nor a name is a version
(cd words && for t in v0.9.0 v0.10.0 v0.11.0-rc1 nightly; do git tag $t; done)
printf 'import words.words;\npub func hi(n: str) -> String { return f"{words.join("HI", n)}!"; }\n' > shout/shout.nili
printf 'words %s v0.9.0\n' "$here/words" > shout/nili.pkg
repo shout
(cd shout && git tag v1)
echo 'pub X = 1;' > bare/bare.nili
repo bare
cp words/words.nili other/words/ && repo other/words && (cd other/words && git tag v1)
printf '# a comment\n\nshout %s Says it loudly\nwords %s Text with a comma\nbare %s\ngone %s/nowhere Not there\nBad-Name x y\n' \
    "$here/shout" "$here/words" "$here/bare" "$here" > list/list.txt
repo list
printf 'import shout.shout;\n\nfunc main() {\n    print(shout.hi("nili"));\n}\n' > app/main.nili
cd app
say "$nili" search
say "$nili" search LOUD
say "$nili" search nothing
# what a package needs comes with it
say "$nili" add shout
cat nili.toml nili.lock
say "$nili" run
# again takes the newest, and the rest of the file stays
printf '# mine\nname = "app"\n\n%s # old\n' "$(cat nili.toml)" > nili.toml
say "$nili" add words
say "$nili" add words@v0.9.0
cat nili.toml nili.lock
# nothing changes when it goes wrong
cp nili.toml pkg.old && cp nili.lock lock.old
say "$nili" add nope
say "$nili" add bare
say "$nili" add gone
say "$nili" add words@v7
say "$nili" add words@
say "$nili" add "$here/other/words"
say "$nili" add "$here/Not-A-Name"
cmp nili.toml pkg.old && cmp nili.lock lock.old && echo same
(mkdir ../fresh && cd ../fresh && "$nili" add words@v7 2> /dev/null; ls)
# a url, a branch, and the list from before when there is no network
say "$nili" add "$here/bare@$(cd ../bare && git branch --show-current)"
# an older project keeps its nili.pkg
mkdir ../older && cp main.nili ../older/ && cd ../older
printf '# mine\nwords %s v0.9.0\n' "$here/words" > nili.pkg
say "$nili" add shout
cat nili.pkg nili.lock
say "$nili" run main.nili
ls
cd ../app
mv ../list ../away
say "$nili" search loud
rm -rf ../cache
say "$nili" search loud
# a list with a file for each package has the version and the commit somebody looked at
mv ../away ../list && cd ../list && mkdir packages
recipe() {
    printf 'about = "%s"\nurl = "%s"\nlicense = "MIT"\nversion = "%s"\ncommit = "%s"\n' "$2" "$here/$1" "$3" "$4" > "packages/$1.toml"
}
recipe words "Text with a comma" v0.9.0 "$(cd ../words && git rev-parse v0.9.0)"
recipe shout "Says it loudly" v1 0123456789012345678901234567890123456789
git add packages && git commit -qm recipes
mkdir ../short && cd ../short
say "$nili" search
say "$nili" add words
say "$nili" add words@v0.10.0
say "$nili" add shout
cat nili.toml
# the module with the name of its package needs no second word, a file next to main goes first
printf 'import words;\n\nfunc main() {\n    print(words.join("a", "b"));\n}\n' > main.nili
say "$nili" run main.nili
printf 'pub func join(a: str, b: str) -> String { return f"mine {a}{b}"; }\n' > words.nili
say "$nili" run main.nili
rm words.nili
sed -i.old 's/^commit.*/commit = "123"/' ../list/packages/words.toml && (cd ../list && git commit -qam short)
say "$nili" add words 2>&1 | sed 's/index-[0-9a-f]*/index/'
# two packages that want different versions of a third
mkdir ../loud && cd ../loud
printf 'pub X = 1;\n' > loud.nili
printf 'link = ["-lnosuchlib", "-Wl,--nosuchflag"]\n\n[packages]\nwords = { url = "%s", version = "v0.10.0" }\n' "$here/words" > nili.toml
repo . && git tag v1.0.0
mkdir ../both && cd ../both
say "$nili" add "$here/words@v0.9.0"
say "$nili" add "$here/loud"
say "$nili" get
say "$nili" add "$here/words@v0.10.0"
# the c libraries of a package are linked, its other flags are not
printf 'import loud;\n\nfunc main() {\n    print(loud.X);\n}\n' > main.nili
"$nili" build main.nili -o out > said 2>&1
echo "exit $? $(grep -o nosuchlib said | sort -u) $(grep -c nosuchflag said)"
