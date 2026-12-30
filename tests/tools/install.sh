# nili install and uninstall with programs in local repos. $1 is nili, $2 a directory to work in
nili=$1
mkdir -p "$2" && cd "$2" || exit 1
export XDG_CACHE_HOME="$2/cache" LOCALAPPDATA="$2/cache" NILI_INSTALL="$2/bin"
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
    (cd "$1" && { [ -d .git ] || git init -q; } && git add . && git commit -qm "$2" && git tag "$2")
}

mkdir -p words game tool/src list/packages work bare
echo 'pub func who() -> str { return "words 1"; }' > words/words.nili && repo words v1.0.0
echo 'pub func who() -> str { return "words 2"; }' > words/words.nili && repo words v1.1.0
# a program without a nili.toml, and with a warning that is not for who installs it
printf 'func main() {\n    unused = 1;\n    print("game 1", arg_count());\n}\n' > game/main.nili && repo game v1.0.0
# one with a name of its own, another main and a package at a version it was written for
printf 'name = "the-tool"\nmain = "src/start.nili"\n\n[packages]\nwords = { url = "%s", version = "v1.0.0" }\n' "$here/words" > tool/nili.toml
printf 'import words;\n\nfunc main() {\n    print("tool 1", words.who(), write_file("made", "x").is_ok());\n}\n' > tool/src/start.nili && repo tool v1.0.0
echo 'pub X = 1;' > bare/bare.nili && repo bare v1.0.0
recipe() {
    printf 'about = "%s"\nurl = "%s"\nlicense = "MIT"\nversion = "%s"\ncommit = "%s"\n' "$1" "$here/$1" "$2" "$(cd "$1" && git rev-parse "$2")" > "list/packages/$3.toml"
}
recipe game v1.0.0 my_game && repo list one

cd work
say "$nili" install
# the list has my_game, a name with - is the same one
say "$nili" install my-game
"$2/bin/my-game" a b
bin=$2/bin
command -v cygpath > /dev/null && bin=$(cygpath -u "$bin")
export PATH="$bin:$PATH"
say "$nili" install "$here/tool"
the-tool && rm made
say "$nili" install
say "$nili" install "$here/bare"
say "$nili" install nothing
say "$nili" install "$here/tool@v3"
ls -A "$2/bin" .
# neither the list of packages nor this directory was touched, and what was fetched is as it was
(cd "$2"/cache/nili/pkg/tool/v1.0.0-*/ && git status --porcelain)

# a file that somebody else put there stays
exe=
[ "$OS" = Windows_NT ] && exe=.exe
echo mine > "$2/bin/game$exe"
say "$nili" install "$here/game"
cat "$2/bin/game$exe"
say "$nili" uninstall game
say "$nili" install "$here/game" --force
game
say "$nili" uninstall game
# another program of the same name
cp -r ../tool ../other-tool
say "$nili" install "$here/other-tool"

# a newer version, of the one in the list only when the list has it
printf 'func main() {\n    print("game 2");\n}\n' > ../game/main.nili && (cd .. && repo game v2.0.0)
sed 's/tool 1/tool 2/' ../tool/src/start.nili > x && mv x ../tool/src/start.nili && (cd .. && repo tool v1.1.0)
say "$nili" install --update
my-game
the-tool && rm made
(cd .. && recipe game v2.0.0 my_game && repo list two)
say "$nili" install --update
my-game
say "$nili" install --update
say "$nili" install my-game@v1.0.0
my-game

# from a directory, with what it has in it right now
sed 's/tool 2/tool now/' ../tool/src/start.nili > x && mv x ../tool/src/start.nili
say "$nili" install ../tool
the-tool && rm made
ls -A ../tool
echo 'func main() { nothing(); }' > main.nili
say "$nili" install .
say "$nili" install
say "$nili" uninstall my_game
say "$nili" uninstall the-tool
say "$nili" uninstall the-tool
say "$nili" install
ls -A "$2/bin"
# one that came broken
printf 'func main() { nothing(); }\n' > ../game/main.nili && (cd .. && repo game v3.0.0)
say "$nili" install "$here/game@v3.0.0"
ls -A "$2/bin"
